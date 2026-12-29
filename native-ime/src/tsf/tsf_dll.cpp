#include <windows.h>
#include <objbase.h>
#include <msctf.h>
#include <atomic>
#include <cwchar>
#include <string>
#include "app_ids.h"
#include "text_service.h"
#include "tsf_guids.h"

namespace opime {

static HINSTANCE g_hinst = nullptr;
static std::atomic<LONG> g_dll_refs{0};

void DllAddRef() {
  ++g_dll_refs;
}

void DllRelease() {
  --g_dll_refs;
}

namespace {

class TextServiceClassFactory final : public IClassFactory {
 public:
  STDMETHODIMP QueryInterface(REFIID riid, void** ppvObj) override {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
      *ppvObj = static_cast<IClassFactory*>(this);
      AddRef();
      return S_OK;
    }
    return E_NOINTERFACE;
  }

  STDMETHODIMP_(ULONG) AddRef() override {
    DllAddRef();
    return 2;
  }

  STDMETHODIMP_(ULONG) Release() override {
    DllRelease();
    return 1;
  }

  STDMETHODIMP CreateInstance(IUnknown* pUnkOuter, REFIID riid, void** ppvObj) override {
    if (!ppvObj) return E_INVALIDARG;
    *ppvObj = nullptr;
    if (pUnkOuter) return CLASS_E_NOAGGREGATION;

    auto* svc = new OfflinePinyinTextService();
    HRESULT hr = svc->QueryInterface(riid, ppvObj);
    svc->Release();
    return hr;
  }

  STDMETHODIMP LockServer(BOOL fLock) override {
    if (fLock) DllAddRef();
    else DllRelease();
    return S_OK;
  }
};

TextServiceClassFactory g_class_factory;

std::wstring GetDllPath() {
  wchar_t path[MAX_PATH] = {0};
  GetModuleFileNameW(g_hinst, path, MAX_PATH);
  return path;
}

bool RegisterComServer() {
  std::wstring clsid_key = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidTextServiceStr;
  HKEY hkey = nullptr;
  if (RegCreateKeyExW(HKEY_LOCAL_MACHINE, clsid_key.c_str(), 0, nullptr, 0,
                      KEY_WRITE, nullptr, &hkey, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  RegSetValueExW(hkey, nullptr, 0, REG_SZ,
                 reinterpret_cast<const BYTE*>(kProductNameZh),
                 static_cast<DWORD>((wcslen(kProductNameZh) + 1) * sizeof(wchar_t)));

  HKEY hsub = nullptr;
  bool ok = false;
  if (RegCreateKeyExW(hkey, L"InprocServer32", 0, nullptr, 0,
                      KEY_WRITE, nullptr, &hsub, nullptr) == ERROR_SUCCESS) {
    std::wstring dll_path = GetDllPath();
    const wchar_t* model = L"Apartment";
    ok = (RegSetValueExW(hsub, nullptr, 0, REG_SZ,
                         reinterpret_cast<const BYTE*>(dll_path.c_str()),
                         static_cast<DWORD>((dll_path.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS) &&
         (RegSetValueExW(hsub, L"ThreadingModel", 0, REG_SZ,
                         reinterpret_cast<const BYTE*>(model),
                         static_cast<DWORD>((wcslen(model) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS);
    RegCloseKey(hsub);
  }
  RegCloseKey(hkey);
  return ok;
}

void UnregisterComServer() {
  std::wstring clsid_key = std::wstring(L"SOFTWARE\\Classes\\CLSID\\") + kClsidTextServiceStr;
  RegDeleteTreeW(HKEY_LOCAL_MACHINE, clsid_key.c_str());
}

bool RegisterTsfProfilesAndCategories() {
  bool need_uninit = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));

  ITfInputProcessorProfileMgr* prof_mgr = nullptr;
  HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                IID_ITfInputProcessorProfileMgr,
                                reinterpret_cast<void**>(&prof_mgr));
  if (FAILED(hr) || !prof_mgr) {
    if (need_uninit) CoUninitialize();
    return false;
  }

  std::wstring dll_path = GetDllPath();
  LANGID zh_hans = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED);
  hr = prof_mgr->RegisterProfile(
      kClsidTextService, zh_hans, kGuidProfile,
      kProductNameZh, static_cast<ULONG>(wcslen(kProductNameZh)),
      dll_path.c_str(), static_cast<ULONG>(dll_path.size()),
      0, nullptr, 0, TRUE, 0);
  prof_mgr->Release();
  if (FAILED(hr)) {
    if (need_uninit) CoUninitialize();
    return false;
  }

  ITfCategoryMgr* cat_mgr = nullptr;
  hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                        IID_ITfCategoryMgr, reinterpret_cast<void**>(&cat_mgr));
  if (SUCCEEDED(hr) && cat_mgr) {
    // 先清理旧版误注册的无效/无 UI 类别，避免现代宿主屏蔽本输入法自绘候选栏
    cat_mgr->UnregisterCategory(kClsidTextService, kTfCatCategoryOfTip, kClsidTextService);
    cat_mgr->UnregisterCategory(kClsidTextService, kTfCatTipCapUiElementEnabled, kClsidTextService);

    const GUID cats[] = {
        kTfCatTipKeyboard,
        kTfCatTipCapSecureMode,
        kTfCatTipCapInputModeCompartment,
        kTfCatTipCapComless,
        kTfCatTipCapImmersiveSupport,
        kTfCatTipCapSystraySupport,
    };
    for (const auto& g : cats) {
      cat_mgr->RegisterCategory(kClsidTextService, g, kClsidTextService);
    }
    cat_mgr->Release();
  }

  if (need_uninit) CoUninitialize();
  return true;
}

void UnregisterTsfProfilesAndCategories() {
  bool need_uninit = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));

  ITfCategoryMgr* cat_mgr = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_ITfCategoryMgr, reinterpret_cast<void**>(&cat_mgr))) && cat_mgr) {
    const GUID cats[] = {
        kTfCatCategoryOfTip,
        kTfCatTipKeyboard,
        kTfCatTipCapSecureMode,
        kTfCatTipCapUiElementEnabled,
        kTfCatTipCapInputModeCompartment,
        kTfCatTipCapComless,
        kTfCatTipCapImmersiveSupport,
        kTfCatTipCapSystraySupport,
    };
    for (const auto& g : cats) {
      cat_mgr->UnregisterCategory(kClsidTextService, g, kClsidTextService);
    }
    cat_mgr->Release();
  }

  ITfInputProcessorProfileMgr* prof_mgr = nullptr;
  if (SUCCEEDED(CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr, CLSCTX_INPROC_SERVER,
                                 IID_ITfInputProcessorProfileMgr,
                                 reinterpret_cast<void**>(&prof_mgr))) && prof_mgr) {
    LANGID zh_hans = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED);
    prof_mgr->UnregisterProfile(kClsidTextService, zh_hans, kGuidProfile, 0);
    prof_mgr->Release();
  }

  if (need_uninit) CoUninitialize();
}

}  // namespace
}  // namespace opime

extern "C" {

BOOL WINAPI DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID /*lpReserved*/) {
  if (dwReason == DLL_PROCESS_ATTACH) {
    opime::g_hinst = hInstance;
    DisableThreadLibraryCalls(hInstance);
  }
  return TRUE;
}

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID* ppv) {
  if (!ppv) return E_INVALIDARG;
  *ppv = nullptr;
  if (!IsEqualCLSID(rclsid, opime::kClsidTextService)) {
    return CLASS_E_CLASSNOTAVAILABLE;
  }
  return opime::g_class_factory.QueryInterface(riid, ppv);
}

STDAPI DllCanUnloadNow(void) {
  return (opime::g_dll_refs.load() <= 0) ? S_OK : S_FALSE;
}

STDAPI DllRegisterServer(void) {
  if (!opime::RegisterComServer()) return E_FAIL;
  if (!opime::RegisterTsfProfilesAndCategories()) return E_FAIL;
  return S_OK;
}

STDAPI DllUnregisterServer(void) {
  opime::UnregisterTsfProfilesAndCategories();
  opime::UnregisterComServer();
  return S_OK;
}

}  // extern "C"

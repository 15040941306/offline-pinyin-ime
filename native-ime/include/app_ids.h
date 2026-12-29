#pragma once

#include <cstdint>

namespace opime {

// 产品标识（完全独立，不依赖也不冲突任何第三方 Rime 前端）
inline constexpr const wchar_t* kProductNameZh = L"离线拼音";
inline constexpr const wchar_t* kProductNameEn = L"Offline Pinyin";
inline constexpr const char* kProductCodeName = "OfflinePinyin";
inline constexpr const char* kProductVersion = "1.1.1";
inline constexpr const wchar_t* kProductVersionW = L"1.1.1";

inline constexpr const wchar_t* kRegAppKey = L"Software\\OfflinePinyin";
inline constexpr const wchar_t* kUserDataFolderName = L"OfflinePinyin";
inline constexpr const wchar_t* kCoreExeName = L"OfflinePinyinCore.exe";
inline constexpr const wchar_t* kMutexName = L"Local\\OfflinePinyinCoreSingleInstance_v1";
inline constexpr const wchar_t* kPipePrefix = L"\\\\.\\pipe\\OfflinePinyinCore_v1_";

// 全新独立 COM CLSID 与 TSF GUID
// CLSID_OfflinePinyinTSF: {8A4E2F10-6B3C-4D91-A725-3E9C1B4D8021}
inline constexpr const wchar_t* kClsidTextServiceStr = L"{8A4E2F10-6B3C-4D91-A725-3E9C1B4D8021}";
// GUID_OfflinePinyinProfile: {D37C91A4-5E28-4F60-9B13-7A8E2C6F4510}
inline constexpr const wchar_t* kGuidProfileStr = L"{D37C91A4-5E28-4F60-9B13-7A8E2C6F4510}";
// Windows 10/11 简体中文 (0804) TSF TIP 字符串
inline constexpr const wchar_t* kTipZhHans =
    L"0804:{8A4E2F10-6B3C-4D91-A725-3E9C1B4D8021}{D37C91A4-5E28-4F60-9B13-7A8E2C6F4510}";

#ifdef _WIN32
#include <guiddef.h>

// {8A4E2F10-6B3C-4D91-A725-3E9C1B4D8021}
inline constexpr GUID kClsidTextService = {
    0x8a4e2f10, 0x6b3c, 0x4d91, {0xa7, 0x25, 0x3e, 0x9c, 0x1b, 0x4d, 0x80, 0x21}};

// {D37C91A4-5E28-4F60-9B13-7A8E2C6F4510}
inline constexpr GUID kGuidProfile = {
    0xd37c91a4, 0x5e28, 0x4f60, {0x9b, 0x13, 0x7a, 0x8e, 0x2c, 0x6f, 0x45, 0x10}};

// {4F1B8D62-2A7E-4C05-8E39-1D5A9C7B6304}
inline constexpr GUID kGuidDisplayAttributeInput = {
    0x4f1b8d62, 0x2a7e, 0x4c05, {0x8e, 0x39, 0x1d, 0x5a, 0x9c, 0x7b, 0x63, 0x04}};
#endif

}  // namespace opime

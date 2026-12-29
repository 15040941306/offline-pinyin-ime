#pragma once

#include <windows.h>
#include <msctf.h>

#ifndef TF_CLIENTID_NULL
#define TF_CLIENTID_NULL ((TfClientId)0)
#endif

namespace opime {

// 标准 Windows TSF 分类 GUID（兼容 MinGW-w64 与 MSVC Windows SDK）
inline constexpr GUID kTfCatCategoryOfTip = {
    0x534c48c1, 0x0607, 0x4098, {0xa5, 0x21, 0x4f, 0xc8, 0x99, 0xc7, 0x3e, 0x90}};

inline constexpr GUID kTfCatTipKeyboard = {
    0x34745c63, 0xb2f0, 0x4784, {0x8b, 0x67, 0x5e, 0x12, 0xc8, 0x70, 0x1a, 0x31}};

inline constexpr GUID kTfCatTipCapSecureMode = {
    0x49d2f9ce, 0x1f5e, 0x11d7, {0xa6, 0xd3, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c}};

inline constexpr GUID kTfCatTipCapUiElementEnabled = {
    0x49d2f9cf, 0x1f5e, 0x11d7, {0xa6, 0xd3, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c}};

inline constexpr GUID kTfCatTipCapInputModeCompartment = {
    0xecf03512, 0x2088, 0x4569, {0x9d, 0x8e, 0x52, 0x46, 0x76, 0x33, 0x00, 0x50}};

inline constexpr GUID kTfCatTipCapComless = {
    0x364215d9, 0x75bc, 0x11d7, {0xa6, 0xef, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c}};

// Windows 8 / 10 / 11 UWP / AppContainer 现代应用支持必备分类
inline constexpr GUID kTfCatTipCapImmersiveSupport = {
    0x13a016df, 0x560b, 0x46cd, {0x94, 0x7a, 0x4c, 0x3a, 0xf1, 0xe0, 0xe3, 0x5d}};

inline constexpr GUID kTfCatTipCapSystraySupport = {
    0x25504fb4, 0x7bab, 0x4bc1, {0x9c, 0x69, 0xcf, 0x81, 0x89, 0x0f, 0x0e, 0xf5}};

// ITfTextInputProcessorEx IID: {6E4E2102-F9CD-433D-B496-303CE03A6507}
inline constexpr IID kIidTfTextInputProcessorEx = {
    0x6e4e2102, 0xf9cd, 0x433d, {0xb4, 0x96, 0x30, 0x3c, 0xe0, 0x3a, 0x65, 0x07}};

// GUID_COMPARTMENT_KEYBOARD_OPENCLOSE: {58273AAD-01BB-4164-95C6-755BA0B5162D}
inline constexpr GUID kGuidCompartmentKeyboardOpenClose = {
    0x58273aad, 0x01bb, 0x4164, {0x95, 0xc6, 0x75, 0x5b, 0xa0, 0xb5, 0x16, 0x2d}};

// GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION: {CCF05DD8-4A87-11D7-A6E2-00065B84435C}
inline constexpr GUID kGuidCompartmentKeyboardInputModeConversion = {
    0xccf05dd8, 0x4a87, 0x11d7, {0xa6, 0xe2, 0x00, 0x06, 0x5b, 0x84, 0x43, 0x5c}};

inline constexpr LONG kTfConvModeNative = 0x0001;
inline constexpr LONG kTfConvModeSymbol = 0x0400;

#ifndef __ITfTextInputProcessorEx_INTERFACE_DEFINED__
struct ITfTextInputProcessorEx : public ITfTextInputProcessor {
  virtual HRESULT STDMETHODCALLTYPE ActivateEx(ITfThreadMgr* ptim,
                                               TfClientId tid,
                                               DWORD dwFlags) = 0;
};
#endif

}  // namespace opime

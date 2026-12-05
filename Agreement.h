#pragma once

#include <windows.h>

// 用户协议弹窗模块。

// 弹窗的三种结局。用 enum class 而不是 BOOL，
// 是因为“对话框资源加载失败”和“用户拒绝”必须区分开：
// 前者不该把程序踢掉，后者才该退出。
enum class AgreementResult
{
    Agreed,         // 点了“同意”
    Declined,       // 关掉了窗口，视为不同意
    Unavailable,    // 对话框资源加载失败，根本弹不出来
};

// 以模态方式弹出用户协议。hParent 会被禁用，关掉弹窗后才返回。
AgreementResult ShowAgreementDialog(HINSTANCE hInstance, HWND hParent);

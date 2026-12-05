#pragma once

#include <windows.h>
#include <string>

// 「本地安装」：把 exe 副本放到当前用户目录，让开机自启指向一个固定路径。
// 只有用户显式输 install 才执行；uninstall 可完整撤销。
// 不写系统目录、不改 HKLM、不需要管理员、不弹 UAC。
//
// 位置：%LOCALAPPDATA%\GiftForYou\gift.exe
// 特意不和 Inno 安装包的 {localappdata}\学长给你们的礼物 用同一个目录，
// 免得 uninstall 误删安装包自己的文件。

std::wstring InstallDirPath();      // 目录
std::wstring InstalledExePath();    // 副本完整路径
bool         IsLocallyInstalled();  // 副本是否存在

// 返回一行给控制台显示的结果文字（含路径和失败原因）
std::wstring InstallToLocal();      // 复制自身到固定位置 + 开启自启
std::wstring UninstallLocal();      // 关闭自启 + 删副本

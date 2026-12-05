#pragma once

#include <windows.h>
#include <string>

// 资源文本模块。
// 把 .rc 里用 RCDATA 引用的 txt 文件，或运行时的外部 txt，读成宽字符串。
// 编码自动识别：UTF-16 LE BOM → UTF-8 BOM → 试 UTF-8 → 按本机 ANSI（中文系统是 GBK）。
// 用户协议和窗口里轮播的文字都走这里，解码逻辑只有一份。

bool LoadResourceText(HINSTANCE hInstance, int resId, std::wstring& outText);

// 运行时读一个外部 txt（绝对路径最稳）。复用同一套解码逻辑。
// 文件不存在 / 打不开 / 内容为空 / 超过 1 MB 都返回 false，调用方自己回退。
bool LoadFileText(const wchar_t* path, std::wstring& outText);

// 把各种换行（\r\n、单独 \r、单独 \n）统一成 \r\n。
// 多行 EDIT 控件只认 \r\n，直接用 \n 会显示成小方块。
std::wstring ToCrlf(const std::wstring& text);

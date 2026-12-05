#pragma once

#include <windows.h>
#include <string>

// 控制台访问密钥：默认密钥写死在 AccessKey.cpp，只保护「敏感命令」。
// 普通命令（help / status / theme ...）随便用；
// 敏感命令（exit / install / uninstall / autostart）必须带正确密钥才执行。
//
// 存储：配置里只存 SHA-256 哈希，不存明文（config.ini 打开也看不到密钥）。
// 旧版本留下的明文 accessKey 行会自动迁移成哈希并删除明文。

// 当前生效的密钥哈希（配置里的优先，没有则用内置默认密钥的哈希）
std::wstring CurrentKeyHash();

// 校验输入是否正确（算 SHA-256 后比对，区分大小写）
bool IsAccessKeyValid(const std::wstring& input);

// 密钥是不是被 key 命令改过（用于状态显示，不泄露明文）
bool IsAccessKeyCustomized();

// 存新密钥到配置（内部算哈希写入；空串 = 删掉配置行恢复默认）
void SaveAccessKey(const std::wstring& value);

// SPDX-FileCopyrightText: 2026 喻斌强
// SPDX-License-Identifier: MIT
// Windows desktop integration: Start Menu shortcut, per-user login autostart, and registry settings cleanup.
#include "platform/platform.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <filesystem>
#include <system_error>

#include <qt_windows.h>

namespace pd::platform {

namespace {

constexpr wchar_t kRunSubKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"PinDesk";
constexpr wchar_t kSettingsOrgSubKey[] = L"Software\\pindesk";
constexpr wchar_t kSettingsAppSubKey[] = L"Software\\pindesk\\pindesk";

bool pathEntryExists(const QString &path)
{
    if (path.isEmpty())
        return false;
    std::error_code error;
    return std::filesystem::symlink_status(QFileInfo(path).filesystemFilePath(), error).type() != std::filesystem::file_type::not_found;
}

bool removePathEntry(const QString &path)
{
    std::error_code error;
    std::filesystem::remove(QFileInfo(path).filesystemFilePath(), error);
    return !error;
}

bool queryRunValue(QString *out = nullptr)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    DWORD type = 0;
    DWORD size = 0;
    const LONG rc = RegQueryValueExW(key, kRunValueName, nullptr, &type, nullptr, &size);
    const bool valid = rc == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size >= sizeof(wchar_t);
    if (valid && out) {
        std::wstring buffer(size / sizeof(wchar_t) + 1, L'\0');
        DWORD readSize = DWORD(buffer.size() * sizeof(wchar_t));
        if (RegQueryValueExW(key, kRunValueName, nullptr, &type, reinterpret_cast<LPBYTE>(buffer.data()), &readSize) == ERROR_SUCCESS)
            *out = QString::fromWCharArray(buffer.c_str());
    }
    RegCloseKey(key);
    return valid;
}

QString formatWinError(LONG code)
{
    wchar_t *text = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD length = FormatMessageW(flags, nullptr, DWORD(code), 0, reinterpret_cast<LPWSTR>(&text), 0, nullptr);
    QString message = length > 0 && text ? QString::fromWCharArray(text, int(length)).trimmed() : QStringLiteral("错误码 %1").arg(code);
    if (text)
        LocalFree(text);
    return message;
}

}  // namespace

QString desktopEntryPath()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::ApplicationsLocation);
    return dir.isEmpty() ? QString() : QDir(dir).filePath(QStringLiteral("PinDesk.lnk"));
}

QString installedDesktopEntry()
{
    const QString path = desktopEntryPath();
    return pathEntryExists(path) ? path : QString();
}

bool installDesktopEntry(QString *message)
{
    const QString exe = QCoreApplication::applicationFilePath();
    const QString path = desktopEntryPath();
    if (path.isEmpty()) {
        if (message)
            *message = QStringLiteral("无法确定开始菜单目录");
        return false;
    }
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir)) {
        if (message)
            *message = QStringLiteral("无法创建目录 %1").arg(QDir::toNativeSeparators(dir));
        return false;
    }
    if (pathEntryExists(path) && !removePathEntry(path)) {
        if (message)
            *message = QStringLiteral("无法替换已有快捷方式 %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    if (!QFile::link(exe, path)) {
        if (message)
            *message = QStringLiteral("无法创建快捷方式 %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    if (message)
        *message = QStringLiteral("已写入 %1\n指向 %2").arg(QDir::toNativeSeparators(path), QDir::toNativeSeparators(exe));
    return true;
}

bool uninstallDesktopEntry(QString *message)
{
    const QString path = desktopEntryPath();
    const bool existed = pathEntryExists(path);
    if (existed && !removePathEntry(path)) {
        if (message)
            *message = QStringLiteral("无法删除 %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    if (message) {
        *message = existed ? QStringLiteral("已删除 %1").arg(QDir::toNativeSeparators(path))
                           : QStringLiteral("没有安装过启动器条目");
    }
    return true;
}

QString autostartEntryPath()
{
    return QStringLiteral("HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\PinDesk");
}

bool autostartEnabled()
{
    QString value;
    return queryRunValue(&value) && !value.trimmed().isEmpty();
}

bool setAutostart(bool on, QString *message)
{
    if (!on) {
        HKEY key = nullptr;
        const LONG openRc = RegOpenKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key);
        if (openRc == ERROR_FILE_NOT_FOUND) {
            if (message)
                *message = QStringLiteral("没有设置过登录时自动启动");
            return true;
        }
        if (openRc != ERROR_SUCCESS) {
            if (message)
                *message = QStringLiteral("无法打开自启动注册表项：%1").arg(formatWinError(openRc));
            return false;
        }
        const LONG deleteRc = RegDeleteValueW(key, kRunValueName);
        RegCloseKey(key);
        if (deleteRc == ERROR_FILE_NOT_FOUND) {
            if (message)
                *message = QStringLiteral("没有设置过登录时自动启动");
            return true;
        }
        if (deleteRc != ERROR_SUCCESS) {
            if (message)
                *message = QStringLiteral("无法删除登录时自动启动：%1").arg(formatWinError(deleteRc));
            return false;
        }
        if (message)
            *message = QStringLiteral("已取消登录时自动启动（%1）").arg(autostartEntryPath());
        return true;
    }

    HKEY key = nullptr;
    const LONG openRc = RegCreateKeyExW(HKEY_CURRENT_USER, kRunSubKey, 0, nullptr, REG_OPTION_NON_VOLATILE, KEY_SET_VALUE, nullptr, &key, nullptr);
    if (openRc != ERROR_SUCCESS) {
        if (message)
            *message = QStringLiteral("无法写入自启动注册表项：%1").arg(formatWinError(openRc));
        return false;
    }
    const QString command = QStringLiteral("\"%1\" background").arg(QDir::toNativeSeparators(QCoreApplication::applicationFilePath()));
    const std::wstring wide = command.toStdWString();
    const LONG setRc = RegSetValueExW(key, kRunValueName, 0, REG_SZ, reinterpret_cast<const BYTE *>(wide.c_str()),
                                      DWORD((wide.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(key);
    if (setRc != ERROR_SUCCESS) {
        if (message)
            *message = QStringLiteral("无法写入登录时自动启动：%1").arg(formatWinError(setRc));
        return false;
    }
    if (message)
        *message = QStringLiteral("已设置登录时自动启动（%1）").arg(autostartEntryPath());
    return true;
}

bool forgetDesktopShortcuts(QString *message)
{
    if (message)
        message->clear();
    return true;
}

QString settingsLocation()
{
    return QStringLiteral("HKCU\\Software\\pindesk\\pindesk");
}

bool hasSavedSettings()
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsAppSubKey, 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    RegCloseKey(key);
    return true;
}

QString savedSettingsProblem()
{
    HKEY key = nullptr;
    const LONG rc = RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsAppSubKey, 0, KEY_READ | KEY_SET_VALUE | DELETE, &key);
    if (rc == ERROR_FILE_NOT_FOUND)
        return {};
    if (rc != ERROR_SUCCESS)
        return QStringLiteral("不能读取或删除 %1：%2").arg(settingsLocation(), formatWinError(rc));
    RegCloseKey(key);
    return {};
}

bool removeSavedSettings(QString *error)
{
    const LONG deleteRc = RegDeleteTreeW(HKEY_CURRENT_USER, kSettingsAppSubKey);
    if (deleteRc != ERROR_SUCCESS && deleteRc != ERROR_FILE_NOT_FOUND) {
        if (error)
            *error = QStringLiteral("没能删除设置：%1（%2）").arg(settingsLocation(), formatWinError(deleteRc));
        return false;
    }

    HKEY orgKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kSettingsOrgSubKey, 0, KEY_READ, &orgKey) == ERROR_SUCCESS) {
        DWORD subKeys = 0;
        DWORD values = 0;
        const LONG infoRc = RegQueryInfoKeyW(orgKey, nullptr, nullptr, nullptr, &subKeys, nullptr, nullptr, &values, nullptr, nullptr,
                                             nullptr, nullptr);
        RegCloseKey(orgKey);
        if (infoRc == ERROR_SUCCESS && subKeys == 0 && values == 0)
            RegDeleteKeyW(HKEY_CURRENT_USER, kSettingsOrgSubKey);
    }
    return true;
}

}  // namespace pd::platform

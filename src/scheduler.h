#pragma once
// scheduler.h - autostart (HKCU Run) and Task Scheduler (schtasks.exe) integration.
#include "config_xml.h"
#include <string>

constexpr const wchar_t* kTaskName = L"BrowserCleaner";
constexpr const wchar_t* kRunValueName = L"BrowserCleaner";

std::wstring ExePath();
// Command-line for schtasks /Create (without the schtasks.exe part). Pure function, unit-tested.
std::wstring BuildSchtasksCreateArgs(const Config& cfg, const std::wstring& exePath);

bool SetAutostart(bool on, const std::wstring& exePath, std::wstring& err);
bool GetAutostart();
// Creates (cfg.schedEnabled) or deletes the scheduled task.
bool ApplySchedule(const Config& cfg, std::wstring& err);

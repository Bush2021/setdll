#include "strings.h"

#include <windows.h>

#include <string>

namespace {

constexpr Strings kEnglish = {
    .locale = L"en-US",
    .drop = L"Drop a browser here",
    .choose = L"Choose a browser…",
    .change = L"Change…",
    .add = L"Add Chrome++",
    .remove = L"Remove Chrome++",
    .not_a_program = L"This isn't a Windows program.",
    .cannot_change = L"setdll can't change this program.",
    .missing_files = L"Files are missing. Extract all of setdll.7z.",
    .in_use = L"Close the browser and try again.",
    .restart = L"Restart the browser to apply the change.",
};

constexpr Strings kChinese = {
    .locale = L"zh-CN",
    .drop = L"把浏览器拖到这里",
    .choose = L"选择浏览器…",
    .change = L"更换…",
    .add = L"添加 Chrome++",
    .remove = L"移除 Chrome++",
    .not_a_program = L"这不是 Windows 程序。",
    .cannot_change = L"setdll 无法修改这个程序。",
    .missing_files = L"缺少文件，请完整解压 setdll.7z。",
    .in_use = L"请先关闭浏览器，再试一次。",
    .restart = L"重启浏览器后生效。",
};

}  // namespace

const Strings& GetStrings() {
  static const bool is_chinese =
      PRIMARYLANGID(::GetUserDefaultUILanguage()) == LANG_CHINESE;
  return is_chinese ? kChinese : kEnglish;
}

std::wstring DescribeError(DWORD error) {
  wchar_t text[256] = L"";
  ::FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS |
                       FORMAT_MESSAGE_MAX_WIDTH_MASK,
                   nullptr, error, 0, text, ARRAYSIZE(text), nullptr);
  return text;
}

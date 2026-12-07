#include <windows.h>
#include <commctrl.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "diagnostics.h"
#include "importer.h"
#include "exporter_presets.h"
#include "../../third_party/aviutl2-sdk/plugin2.h"

namespace {

using AddHandlerScriptFile = bool(__cdecl*)(LPCWSTR filepath);

HINSTANCE module_instance = nullptr;
bool video_handler_registered = false;
bool srt_handler_registered = false;
constexpr wchar_t registry_key[] = L"Software\\SRTrack";

struct ImporterSettings {
  bool video_pair = true;
  bool srt_drop = true;
  bool fix = false;
  bool preview_enabled = true;
  bool preview_diagnostics = false;
};

ImporterSettings importer_settings;
constexpr int settings_tab_id = 2010;
HWND settings_page = nullptr;
HWND presets_page = nullptr;
HWND diagnostics_page = nullptr;

bool read_dword(HKEY key, const wchar_t* name, bool fallback) {
  DWORD type = 0, value = 0, size = sizeof(value);
  if (RegQueryValueExW(key, name, nullptr, &type,
                       reinterpret_cast<BYTE*>(&value), &size) != ERROR_SUCCESS ||
      type != REG_DWORD || size != sizeof(value)) {
    return fallback;
  }
  return value != 0;
}

void load_importer_settings() {
  ImporterSettings loaded;
  HKEY key = nullptr;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, registry_key, 0, KEY_QUERY_VALUE,
                    &key) != ERROR_SUCCESS) {
    importer_settings = loaded;
    return;
  }
  loaded.video_pair = read_dword(key, L"importer_video_pair", loaded.video_pair);
  loaded.srt_drop = read_dword(key, L"importer_srt_drop", loaded.srt_drop);
  // Preserve the existing user's independent-SRT selection during the
  // pre-release rename, then persist subsequent changes under the new key.
  loaded.fix = read_dword(key, L"importer_srt_fix",
                          read_dword(key, L"importer_srt_standalone", loaded.fix));
  loaded.preview_enabled = read_dword(key, L"preview_enabled", loaded.preview_enabled);
  loaded.preview_diagnostics = read_dword(key, L"preview_diagnostics", loaded.preview_diagnostics);
  RegCloseKey(key);
  importer_settings = loaded;
}

bool save_importer_settings(const ImporterSettings& settings) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, registry_key, 0, nullptr, 0,
                      KEY_SET_VALUE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
    return false;
  }
  const auto put = [key](const wchar_t* name, bool value) {
    const DWORD stored = value ? 1 : 0;
    return RegSetValueExW(key, name, 0, REG_DWORD,
                          reinterpret_cast<const BYTE*>(&stored),
                          sizeof(stored)) == ERROR_SUCCESS;
  };
  const bool ok = put(L"importer_video_pair", settings.video_pair) &&
                  put(L"importer_srt_drop", settings.srt_drop) &&
                  put(L"importer_srt_fix", settings.fix) &&
                  put(L"preview_enabled", settings.preview_enabled) &&
                  put(L"preview_diagnostics", settings.preview_diagnostics);
  RegCloseKey(key);
  return ok;
}

std::string wide_to_utf8(const wchar_t* value) {
  if (!value || !*value) return {};
  const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
                                       nullptr, 0, nullptr, nullptr);
  if (size <= 1) return {};
  std::string result(static_cast<size_t>(size), '\0');
  if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1,
                           result.data(), size, nullptr, nullptr)) {
    return {};
  }
  result.pop_back();
  return result;
}

bool read_file(const wchar_t* path, std::string& output) {
  HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER size{};
  bool ok = GetFileSizeEx(file, &size) && size.QuadPart >= 0 &&
            size.QuadPart <= 16 * 1024 * 1024;
  if (ok) {
    output.resize(static_cast<size_t>(size.QuadPart));
    DWORD read = 0;
    ok = output.empty() ||
         (ReadFile(file, output.data(), static_cast<DWORD>(output.size()),
                   &read, nullptr) && read == output.size());
  }
  CloseHandle(file);
  return ok;
}

int srt_length_frames(const wchar_t* path, const EDIT_INFO* info, bool* has_usable_end,
                      int64_t* largest_end_ms) {
  if (has_usable_end) *has_usable_end = false;
  if (largest_end_ms) *largest_end_ms = 0;
  if (!info || info->rate <= 0 || info->scale <= 0) return 0;
  std::string contents;
  if (!read_file(path, contents)) return 0;
  int64_t largest_ms = 0;
  size_t pos = 0;
  while ((pos = contents.find("-->", pos)) != std::string::npos) {
    int hours = 0, minutes = 0, seconds = 0, milliseconds = 0;
    if (sscanf_s(contents.c_str() + pos, "--> %d:%d:%d,%d", &hours, &minutes,
                 &seconds, &milliseconds) == 4 ||
        sscanf_s(contents.c_str() + pos, "--> %d:%d:%d.%d", &hours, &minutes,
                 &seconds, &milliseconds) == 4) {
      largest_ms = (std::max)(largest_ms,
          (((static_cast<int64_t>(hours) * 60 + minutes) * 60 + seconds) * 1000 + milliseconds));
    }
    pos += 3;
  }
  if (largest_ms <= 0) return 0;
  if (largest_end_ms) *largest_end_ms = largest_ms;
  const int64_t frames = (largest_ms * info->rate + 999 * info->scale) /
                         (1000 * info->scale);
  if (has_usable_end) *has_usable_end = true;
  return static_cast<int>((std::max)(int64_t{1}, frames));
}

std::string format_srt_duration(int64_t duration_ms) {
  char value[32]{};
  std::snprintf(value, sizeof(value), "%lld.%03lld",
                static_cast<long long>(duration_ms / 1000),
                static_cast<long long>(duration_ms % 1000));
  return value;
}

void on_srt_file_drop(EDIT_SECTION* edit, LPCWSTR file) {
  if (!edit || !edit->info) {
    add_diagnostic(DiagnosticSeverity::error, L"Importer", L"IMP-SRT-DROP-EDIT",
                   L"SRTの配置先を取得できません。", L"SRTは取り込まれませんでした。");
    return;
  }
  if (!file) {
    add_diagnostic(DiagnosticSeverity::error, L"Importer", L"IMP-SRT-DROP-FILE",
                   L"SRTファイルを取得できません。", L"SRTは取り込まれませんでした。");
    return;
  }
  std::string path = wide_to_utf8(file);
  if (path.empty() || path.find_first_of("\r\n") != std::string::npos) {
    add_diagnostic(DiagnosticSeverity::error, L"Importer", L"IMP-SRT-DROP-PATH",
                   L"SRTファイルのパスを確認できません。", L"SRTは取り込まれませんでした。");
    return;
  }
  bool has_usable_end = false;
  int64_t largest_end_ms = 0;
  int length = srt_length_frames(file, edit->info, &has_usable_end, &largest_end_ms);
  int layer = edit->info->layer;
  int frame = edit->info->frame;
  const bool used_drop_position = edit->get_mouse_layer_frame &&
      edit->get_mouse_layer_frame(&layer, &frame);
  if (!has_usable_end) length = 0;
  const wchar_t* effect = importer_settings.fix
      ? L"SRTrackObject(fix)" : L"SRTrackObject";
  OBJECT_HANDLE object = edit->create_object(effect, layer, frame, length);
  if (!object) {
    add_diagnostic(DiagnosticSeverity::error, L"Importer", L"IMP-SRT-OBJECT-CREATE",
                   L"オブジェクトを作成できません。", L"SRTは取り込まれませんでした。",
                   effect, layer, frame, length > 0 ? frame + length - 1 : frame);
    return;
  }
  // This is intentionally not an alias: a lone SRT has no paired media or
  // group structure to reproduce.  It is the same Object a user can insert
  // from AviUtl2's Object menu, with only its initial values supplied here.
  edit->set_object_item_value(object, effect, L"SRT ファイル", path.c_str());
  const std::string source_duration = has_usable_end
      ? format_srt_duration(largest_end_ms) : "0.000";
  edit->set_object_item_value(object, effect, L"全長", source_duration.c_str());
  edit->set_object_item_value(object, effect, L"字幕プレビュー", "1");
  OBJECT_LAYER_FRAME location{layer, frame, length > 0 ? frame + length - 1 : frame};
  if (edit->get_object_layer_frame) location = edit->get_object_layer_frame(object);
  if (!has_usable_end) {
    add_diagnostic(DiagnosticSeverity::warning, L"Importer",
                   L"IMP-SRT-DURATION-FALLBACK",
                   L"SRTの終了時刻を読み取れません。",
                   L"AviUtl2が自動調整した長さでオブジェクトを配置しました。", effect,
                   location.layer, location.start, location.end);
  }
  add_diagnostic(DiagnosticSeverity::warning, L"Importer", L"IMP-SRT-OBJECT-CREATED",
                 L"GCMZDrops2を経由せずSRTを単体で配置しました。",
                 used_drop_position ? L"ドロップ位置に近い位置へ配置しました。"
                                    : L"選択レイヤー・カーソル位置へ配置しました。",
                 effect, location.layer, location.start, location.end);
}

void refresh_diagnostic_log(HWND dialog) {
  HWND list = diagnostics_page ? GetDlgItem(diagnostics_page, 2005)
                               : GetDlgItem(dialog, 2005);
  if (!list) return;
  SendMessageW(list, LB_RESETCONTENT, 0, 0);
  const auto entries = snapshot_diagnostics();
  if (entries.empty()) {
    SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"診断ログはありません。"));
    return;
  }
  for (const auto& entry : entries) {
    std::wstring line = L"[";
    line += diagnostic_severity_name(entry.severity);
    line += L"] ";
    line += entry.feature;
    line += L" ";
    line += entry.code;
    line += L" — ";
    line += entry.message;
    SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
  }
}

HWND settings_control(HWND dialog, int id) {
  HWND control = GetDlgItem(dialog, id);
  if (control) return control;
  if (settings_page && (control = GetDlgItem(settings_page, id))) return control;
  if (presets_page && (control = GetDlgItem(presets_page, id))) return control;
  if (diagnostics_page && (control = GetDlgItem(diagnostics_page, id))) return control;
  return nullptr;
}

uint32_t selected_preset_id(HWND dialog) {
  HWND list = settings_control(dialog, 2101);
  const int selection = list ? static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0)) : LB_ERR;
  if (selection == LB_ERR) return UINT_MAX;
  return static_cast<uint32_t>(SendMessageW(list, LB_GETITEMDATA, selection, 0));
}

std::wstring selected_preset_name(HWND dialog) {
  HWND list = settings_control(dialog, 2101);
  const int selection = list ? static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0)) : LB_ERR;
  if (selection == LB_ERR) return {};
  const int length = static_cast<int>(SendMessageW(list, LB_GETTEXTLEN, selection, 0));
  std::vector<wchar_t> value(static_cast<size_t>(length) + 1);
  SendMessageW(list, LB_GETTEXT, selection, reinterpret_cast<LPARAM>(value.data()));
  return value.data();
}

void refresh_preset_list(HWND dialog, uint32_t select_id = UINT_MAX) {
  HWND list = settings_control(dialog, 2101);
  if (!list) return;
  SendMessageW(list, LB_RESETCONTENT, 0, 0);
  for (const auto& preset : exporter_preset_summaries()) {
    const LRESULT index = SendMessageW(list, LB_ADDSTRING, 0,
                                       reinterpret_cast<LPARAM>(preset.name.c_str()));
    SendMessageW(list, LB_SETITEMDATA, index, preset.id);
    if (preset.id == select_id) SendMessageW(list, LB_SETCURSEL, index, 0);
  }
  if (SendMessageW(list, LB_GETCURSEL, 0, 0) == LB_ERR &&
      SendMessageW(list, LB_GETCOUNT, 0, 0) > 0) {
    SendMessageW(list, LB_SETCURSEL, 0, 0);
  }
  const bool editable = selected_preset_id(dialog) != 0 &&
                        selected_preset_id(dialog) != UINT_MAX;
  EnableWindow(settings_control(dialog, 2102), editable);
  EnableWindow(settings_control(dialog, 2103), editable);
}

void enable_srt_object_choices(HWND dialog) {
  const HWND srt_drop = settings_control(dialog, 2002);
  const BOOL enabled = srt_drop && SendMessageW(srt_drop, BM_GETCHECK, 0, 0) == BST_CHECKED;
  EnableWindow(settings_control(dialog, 2003), enabled);
  EnableWindow(settings_control(dialog, 2004), enabled);
}

void show_settings_tab(HWND dialog, int tab) {
  ShowWindow(settings_page, tab == 0 ? SW_SHOW : SW_HIDE);
  ShowWindow(presets_page, tab == 1 ? SW_SHOW : SW_HIDE);
  ShowWindow(diagnostics_page, tab == 2 ? SW_SHOW : SW_HIDE);
}

INT_PTR CALLBACK settings_page_dialog(HWND page, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_COMMAND) return SendMessageW(GetParent(page), message, wparam, lparam);
  return FALSE;
}

struct RenamePresetDialogData { uint32_t id; std::wstring name; };

INT_PTR CALLBACK rename_preset_dialog(HWND dialog, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_INITDIALOG) {
    SetWindowLongPtrW(dialog, GWLP_USERDATA, lparam);
    const auto* data = reinterpret_cast<const RenamePresetDialogData*>(lparam);
    SetWindowTextW(GetDlgItem(dialog, 2110), data->name.c_str());
    SendMessageW(GetDlgItem(dialog, 2110), EM_SETSEL, 0, -1);
    return TRUE;
  }
  if (message == WM_COMMAND && LOWORD(wparam) == IDOK) {
    const auto* data = reinterpret_cast<const RenamePresetDialogData*>(GetWindowLongPtrW(dialog, GWLP_USERDATA));
    const int length = GetWindowTextLengthW(GetDlgItem(dialog, 2110));
    std::vector<wchar_t> name(static_cast<size_t>(length) + 1);
    GetWindowTextW(GetDlgItem(dialog, 2110), name.data(), length + 1);
    std::wstring error;
    if (!data || !rename_exporter_preset(data->id, name.data(), error)) {
      MessageBoxW(dialog, error.empty() ? L"プリセット名を変更できませんでした。" : error.c_str(),
                  L"プリセット名を変更", MB_ICONWARNING);
      return TRUE;
    }
    EndDialog(dialog, IDOK);
    return TRUE;
  }
  if ((message == WM_COMMAND && LOWORD(wparam) == IDCANCEL) || message == WM_CLOSE) {
    EndDialog(dialog, IDCANCEL);
    return TRUE;
  }
  return FALSE;
}

INT_PTR CALLBACK importer_settings_dialog(HWND dialog, UINT message,
                                           WPARAM wparam, LPARAM lparam) {
  switch (message) {
    case WM_INITDIALOG: {
      HWND tabs = GetDlgItem(dialog, settings_tab_id);
      TCITEMW item{};
      item.mask = TCIF_TEXT;
      item.pszText = const_cast<LPWSTR>(L"設定");
      SendMessageW(tabs, TCM_INSERTITEMW, 0, reinterpret_cast<LPARAM>(&item));
      item.pszText = const_cast<LPWSTR>(L"プリセット管理");
      SendMessageW(tabs, TCM_INSERTITEMW, 1, reinterpret_cast<LPARAM>(&item));
      item.pszText = const_cast<LPWSTR>(L"診断ログ");
      SendMessageW(tabs, TCM_INSERTITEMW, 2, reinterpret_cast<LPARAM>(&item));
      settings_page = CreateDialogParamW(module_instance, MAKEINTRESOURCEW(106), dialog,
                                          settings_page_dialog, 0);
      presets_page = CreateDialogParamW(module_instance, MAKEINTRESOURCEW(111), dialog,
                                         settings_page_dialog, 0);
      diagnostics_page = CreateDialogParamW(module_instance, MAKEINTRESOURCEW(107), dialog,
                                             settings_page_dialog, 0);
      RECT area{};
      GetClientRect(tabs, &area);
      TabCtrl_AdjustRect(tabs, FALSE, &area);
      MapWindowPoints(tabs, dialog, reinterpret_cast<POINT*>(&area), 2);
      const int width = area.right - area.left;
      const int height = area.bottom - area.top;
      SetWindowPos(settings_page, HWND_TOP, area.left, area.top, width, height, SWP_NOACTIVATE);
      SetWindowPos(presets_page, HWND_TOP, area.left, area.top, width, height, SWP_NOACTIVATE);
      SetWindowPos(diagnostics_page, HWND_TOP, area.left, area.top, width, height, SWP_NOACTIVATE);
      TabCtrl_SetCurSel(tabs, 0);
      show_settings_tab(dialog, 0);
      SendMessageW(settings_control(dialog, 2001), BM_SETCHECK,
                   importer_settings.video_pair ? BST_CHECKED : BST_UNCHECKED, 0);
      SendMessageW(settings_control(dialog, 2002), BM_SETCHECK,
                   importer_settings.srt_drop ? BST_CHECKED : BST_UNCHECKED, 0);
      SendMessageW(settings_control(dialog, 2008), BM_SETCHECK,
                   importer_settings.preview_enabled ? BST_CHECKED : BST_UNCHECKED, 0);
      SendMessageW(settings_control(dialog, 2009), BM_SETCHECK,
                   importer_settings.preview_diagnostics ? BST_CHECKED : BST_UNCHECKED, 0);
      CheckRadioButton(settings_page, 2003, 2004, importer_settings.fix ? 2004 : 2003);
      enable_srt_object_choices(dialog);
      refresh_preset_list(dialog);
      refresh_diagnostic_log(dialog);
      return TRUE;
    }
    case WM_NOTIFY: {
      const auto* notification = reinterpret_cast<const NMHDR*>(lparam);
      if (notification && notification->idFrom == settings_tab_id &&
          notification->code == TCN_SELCHANGE) {
        show_settings_tab(dialog, TabCtrl_GetCurSel(GetDlgItem(dialog, settings_tab_id)));
        return TRUE;
      }
      break;
    }
    case WM_COMMAND:
      if (LOWORD(wparam) == 2002) {
        enable_srt_object_choices(dialog);
        return TRUE;
      }
      if (LOWORD(wparam) == 2101 && HIWORD(wparam) == LBN_SELCHANGE) {
        refresh_preset_list(dialog, selected_preset_id(dialog));
        return TRUE;
      }
      if (LOWORD(wparam) == 2102) {
        const uint32_t id = selected_preset_id(dialog);
        if (id == 0 || id == UINT_MAX) return TRUE;
        RenamePresetDialogData data{id, selected_preset_name(dialog)};
        if (DialogBoxParamW(module_instance, MAKEINTRESOURCEW(112), dialog,
                            rename_preset_dialog, reinterpret_cast<LPARAM>(&data)) == IDOK) {
          refresh_preset_list(dialog, id);
        }
        return TRUE;
      }
      if (LOWORD(wparam) == 2103) {
        const uint32_t id = selected_preset_id(dialog);
        const std::wstring name = selected_preset_name(dialog);
        if (id == 0 || id == UINT_MAX) return TRUE;
        HWND list = settings_control(dialog, 2101);
        const int selection = static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0));
        const int count = static_cast<int>(SendMessageW(list, LB_GETCOUNT, 0, 0));
        uint32_t next_id = 0;
        if (selection + 1 < count) {
          next_id = static_cast<uint32_t>(SendMessageW(list, LB_GETITEMDATA, selection + 1, 0));
        } else if (selection > 0) {
          next_id = static_cast<uint32_t>(SendMessageW(list, LB_GETITEMDATA, selection - 1, 0));
        }
        const std::wstring prompt = L"「" + name + L"」を削除しますか？";
        if (MessageBoxW(dialog, prompt.c_str(), L"プリセットを削除", MB_YESNO | MB_ICONWARNING) == IDYES) {
          std::wstring error;
          if (!delete_exporter_preset(id, error)) {
            MessageBoxW(dialog, error.empty() ? L"プリセットを削除できませんでした。" : error.c_str(),
                        L"プリセットを削除", MB_ICONERROR);
          }
          refresh_preset_list(dialog, next_id);
        }
        return TRUE;
      }
      if (LOWORD(wparam) == 2104) {
        std::wstring error;
        if (!export_exporter_presets(dialog, error)) {
          MessageBoxW(dialog, error.c_str(), L"プリセットをエクスポート", MB_ICONERROR);
        }
        return TRUE;
      }
      if (LOWORD(wparam) == 2105) {
        std::wstring error;
        if (!import_exporter_presets(dialog, error)) {
          MessageBoxW(dialog, error.c_str(), L"プリセットをインポート", MB_ICONERROR);
        }
        refresh_preset_list(dialog);
        return TRUE;
      }
      if (LOWORD(wparam) == 2006) {
        if (!copy_diagnostic_report(dialog)) {
          MessageBoxW(dialog, L"診断情報をクリップボードへコピーできませんでした。",
                      L"SRTrack 診断ログ", MB_ICONWARNING);
        }
        return TRUE;
      }
      if (LOWORD(wparam) == 2007) {
        clear_diagnostics();
        refresh_diagnostic_log(dialog);
        return TRUE;
      }
      if (LOWORD(wparam) == IDOK) {
        ImporterSettings next;
        next.video_pair = SendMessageW(settings_control(dialog, 2001), BM_GETCHECK, 0, 0) == BST_CHECKED;
        next.srt_drop = SendMessageW(settings_control(dialog, 2002), BM_GETCHECK, 0, 0) == BST_CHECKED;
        next.fix = SendMessageW(settings_control(dialog, 2004), BM_GETCHECK, 0, 0) == BST_CHECKED;
        next.preview_enabled = SendMessageW(settings_control(dialog, 2008), BM_GETCHECK, 0, 0) == BST_CHECKED;
        next.preview_diagnostics = SendMessageW(settings_control(dialog, 2009), BM_GETCHECK, 0, 0) == BST_CHECKED;
        if (!save_importer_settings(next)) {
          MessageBoxW(dialog, L"設定を保存できませんでした。",
                      L"SRTrack 設定", MB_ICONERROR);
          return TRUE;
        }
        importer_settings = next;
        EndDialog(dialog, IDOK);
        return TRUE;
      }
      if (LOWORD(wparam) == IDCANCEL) {
        EndDialog(dialog, IDCANCEL);
        return TRUE;
      }
      break;
    case WM_CLOSE:
      EndDialog(dialog, IDCANCEL);
      return TRUE;
  }
  return FALSE;
}

void open_importer_settings(HWND hwnd, HINSTANCE dll_hinst) {
  DialogBoxParamW(dll_hinst ? dll_hinst : module_instance,
                  MAKEINTRESOURCEW(102), hwnd, importer_settings_dialog, 0);
}

bool get_script_path(wchar_t* path, DWORD capacity, const wchar_t* script_name) {
  const DWORD length = GetModuleFileNameW(module_instance, path, capacity);
  if (length == 0 || length >= capacity) return false;
  wchar_t* slash = wcsrchr(path, L'\\');
  if (!slash) return false;
  const size_t directory_length = static_cast<size_t>(slash - path + 1);
  const size_t script_length = wcslen(script_name);
  if (directory_length + script_length + 1 > capacity) return false;
  memcpy(path + directory_length, script_name, (script_length + 1) * sizeof(wchar_t));
  return true;
}

struct HandlerRegistrationDiagnostics {
  const wchar_t* success_code;
  const wchar_t* gcmzdrops_unavailable_code;
  const wchar_t* api_unavailable_code;
  const wchar_t* script_path_code;
  const wchar_t* rejected_code;
  const wchar_t* success_message;
  const wchar_t* script_path_message;
  const wchar_t* rejected_message;
  const wchar_t* gcmzdrops_unavailable_result;
  const wchar_t* fallback_result;
};

bool register_handler_script(const wchar_t* script_name, bool& registered,
                             const HandlerRegistrationDiagnostics& diagnostics) {
  if (registered) return true;
  const HMODULE gcmz = GetModuleHandleW(L"GCMZDrops.aux2");
  if (!gcmz) {
    add_diagnostic(DiagnosticSeverity::warning, L"Importer",
                   diagnostics.gcmzdrops_unavailable_code,
                   L"GCMZDrops2を利用できません。",
                   diagnostics.gcmzdrops_unavailable_result);
    return false;
  }
  const auto add_handler = reinterpret_cast<AddHandlerScriptFile>(
      GetProcAddress(gcmz, "AddHandlerScriptFile"));
  if (!add_handler) {
    add_diagnostic(DiagnosticSeverity::warning, L"Importer",
                   diagnostics.api_unavailable_code,
                   L"GCMZDrops2の取込APIを利用できません。", diagnostics.fallback_result);
    return false;
  }
  wchar_t script_path[32768];
  if (!get_script_path(script_path, _countof(script_path), script_name)) {
    add_diagnostic(DiagnosticSeverity::warning, L"Importer", diagnostics.script_path_code,
                   diagnostics.script_path_message, diagnostics.fallback_result);
    return false;
  }
  registered = add_handler(script_path);
  add_diagnostic(registered ? DiagnosticSeverity::info : DiagnosticSeverity::warning,
                 L"Importer", registered ? diagnostics.success_code : diagnostics.rejected_code,
                 registered ? diagnostics.success_message : diagnostics.rejected_message,
                 registered ? L"正常動作です。" : diagnostics.fallback_result);
  return registered;
}

void register_video_handler_script() {
  register_handler_script(L"SRTrack.lua", video_handler_registered,
                          {L"IMP-VIDEO-HANDLER-REGISTERED",
                           L"IMP-VIDEO-HANDLER-GCMZDROPS-UNAVAILABLE",
                           L"IMP-VIDEO-HANDLER-API-UNAVAILABLE",
                           L"IMP-VIDEO-HANDLER-SCRIPT-PATH",
                           L"IMP-VIDEO-HANDLER-REJECTED",
                           L"動画ペア取込を準備しました。",
                           L"動画ペア取込用の設定を準備できません。",
                           L"動画ペア取込を登録できません。",
                           L"動画は通常のドロップとして扱います。",
                           L"動画は通常のドロップとして扱います。"});
}

void register_srt_handler_script() {
  const wchar_t* script_name = importer_settings.fix ? L"SRTrackSrtFix.lua"
                                                       : L"SRTrackSrt.lua";
  register_handler_script(script_name, srt_handler_registered,
                          {L"IMP-SRT-HANDLER-REGISTERED",
                           L"IMP-SRT-HANDLER-GCMZDROPS-UNAVAILABLE",
                           L"IMP-SRT-HANDLER-API-UNAVAILABLE",
                           L"IMP-SRT-HANDLER-SCRIPT-PATH",
                           L"IMP-SRT-HANDLER-REJECTED",
                           L"SRT単体取込を準備しました。",
                           L"SRT単体取込用の設定を準備できません。",
                           L"SRT単体取込を登録できません。",
                           L"GCMZDrops2を経由せずSRT取込を続けます。",
                           L"GCMZDrops2を経由せずSRT取込を続けます。"});
}

}  // namespace

void initialize_importer(HINSTANCE instance) { module_instance = instance; }
void register_importer(HOST_APP_TABLE* host) {
  load_importer_settings();
  if (!host) return;
  // Each entrance is registered independently. Disabled entrances do not
  // participate in the host's file-drop dispatch at all.
  if (importer_settings.video_pair) register_video_handler_script();
  if (importer_settings.srt_drop) register_srt_handler_script();
  if (importer_settings.srt_drop && host->register_file_drop_handler) {
    host->register_file_drop_handler(L"SRTrack SRT", L"SRT 字幕 (*.srt)\0*.srt\0\0",
                                     on_srt_file_drop);
  }
  if (host->register_config_menu) {
    host->register_config_menu(L"SRTrack 設定…", open_importer_settings);
  }
}

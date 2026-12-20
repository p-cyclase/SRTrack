#pragma once

#include <cstdint>
#include <string>
#include <vector>

enum class MergeSeparator { newline, half_space, full_space };

struct Settings {
  bool all = true, range_all = true, text = true, dialogue = true, srtrack = true;
  bool keep_ruby = true, keep_emoji = true, reflect_timing = true;
  bool dialogue_script = false, dialogue_script_colon = false;
  bool merge_separator_enabled = false, upper_layer_first = true;
  bool round_timing = false, offset_enabled = false, name_regex = false;
  MergeSeparator merge_separator = MergeSeparator::newline;
  std::wstring numbers = L"", names = L"", offset = L"0.000";
  std::wstring merge_duration = L"1.000", extension_duration = L"1.000";
  std::wstring gap_completion = L"1.000", round_interval = L"1.000";
};

struct ExporterPresetSummary {
  uint32_t id = 0;
  std::wstring name;
};

// The exporter owns the preset store.  The settings panel uses this narrow
// interface so it can manage names without depending on exporter UI state.
void initialize_exporter_presets();
std::vector<ExporterPresetSummary> exporter_preset_summaries();
bool rename_exporter_preset(uint32_t id, const std::wstring& name, std::wstring& error);
bool delete_exporter_preset(uint32_t id, std::wstring& error);
bool export_exporter_presets(HWND owner, std::wstring& error);
bool import_exporter_presets(HWND owner, std::wstring& error);

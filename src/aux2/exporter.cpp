#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <commdlg.h>
#include <commctrl.h>
#include <shellapi.h>
#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <cwctype>
#include <set>
#include <string>
#include <vector>
#include "core.h"
#include "diagnostics.h"
#include "../../third_party/aviutl2-sdk/plugin2.h"
#include "importer.h"

#pragma comment(lib, "Shell32.lib")

static HINSTANCE module_handle;
static EDIT_HANDLE* export_edit_handle;
enum class MergeSeparator { newline, half_space, full_space };
struct Settings {
 bool all=true, range_all=true, text=true, dialogue=true, srtrack=true;
 bool keep_ruby=true, keep_emoji=true, reflect_timing=true, dialogue_script=false, dialogue_script_colon=false, merge_separator_enabled=false, upper_layer_first=true, round_timing=false, offset_enabled=false;
 MergeSeparator merge_separator=MergeSeparator::newline;
 std::wstring numbers=L"", names=L"", offset=L"0.000", merge_duration=L"1.000", extension_duration=L"1.000", gap_completion=L"1.000", round_interval=L"1.000";
};
static Settings settings;
static constexpr wchar_t registry_key[]=L"Software\\SRTrack";

static std::wstring read_string(HKEY k,const wchar_t* name,const std::wstring& fallback) {
 DWORD type=0,size=0;
 if(RegQueryValueExW(k,name,nullptr,&type,nullptr,&size)!=ERROR_SUCCESS || type!=REG_SZ || size>131072 || size<sizeof(wchar_t)) return fallback;
 std::vector<wchar_t> b(size/sizeof(wchar_t)+1,0);
 if(RegQueryValueExW(k,name,nullptr,&type,(BYTE*)b.data(),&size)!=ERROR_SUCCESS) return fallback;
 return b.data();
}
static bool restore_offset_enabled(const std::wstring& saved_toggle,const std::wstring& saved_offset){
 if(!saved_toggle.empty())return saved_toggle==L"1";
 int64_t offset=0;return parse_offset(saved_offset,offset)&&offset!=0;
}
static void load_settings() {
 HKEY k; if(RegOpenKeyExW(HKEY_CURRENT_USER,registry_key,0,KEY_QUERY_VALUE,&k)!=ERROR_SUCCESS)return;
 settings.all=read_string(k,L"scope",L"all")==L"all";
 settings.range_all=read_string(k,L"range",L"all")==L"all";
 settings.text=read_string(k,L"text",L"1")==L"1";
 settings.dialogue=read_string(k,L"dialogue",L"1")==L"1";
 settings.srtrack=read_string(k,L"srtrack",L"1")==L"1";
 settings.keep_ruby=read_string(k,L"keep_ruby",L"1")==L"1";
 settings.keep_emoji=read_string(k,L"keep_emoji",L"1")==L"1";
 settings.reflect_timing=read_string(k,L"reflect_timing",L"1")==L"1";
 settings.dialogue_script=read_string(k,L"dialogue_script",L"0")==L"1";
 settings.dialogue_script_colon=read_string(k,L"dialogue_script_format",L"quote")==L"colon";
 settings.merge_separator_enabled=read_string(k,L"merge_separator_enabled",L"0")==L"1";
 const auto merge_separator=read_string(k,L"merge_separator",L"newline");
 settings.merge_separator=merge_separator==L"half_space"?MergeSeparator::half_space:merge_separator==L"full_space"?MergeSeparator::full_space:MergeSeparator::newline;
 settings.upper_layer_first=read_string(k,L"simultaneous_order",L"upper")==L"upper";
 settings.round_timing=read_string(k,L"round_timing",L"0")==L"1";
 settings.numbers=read_string(k,L"numbers",L"");settings.names=read_string(k,L"names",L"");
 settings.offset=read_string(k,L"offset",L"0.000");
 settings.offset_enabled=restore_offset_enabled(read_string(k,L"offset_enabled",L""),settings.offset);
 const auto legacy_minimum=read_string(k,L"final_min",L"1.000");
 settings.merge_duration=read_string(k,L"caption_merge_duration",legacy_minimum);
 settings.extension_duration=read_string(k,L"caption_extension_duration",legacy_minimum);
 settings.gap_completion=read_string(k,L"gap_completion_duration",read_string(k,L"gap_interpolation",L"1.000"));
 settings.round_interval=read_string(k,L"round_interval",L"1.000");
 RegCloseKey(k);
}
static bool save_settings() {
 HKEY k; if(RegCreateKeyExW(HKEY_CURRENT_USER,registry_key,0,nullptr,0,KEY_SET_VALUE,nullptr,&k,nullptr)!=ERROR_SUCCESS)return false;
 bool ok=true;
 auto put=[&](const wchar_t* n,const std::wstring& v){if(RegSetValueExW(k,n,0,REG_SZ,(const BYTE*)v.c_str(),DWORD((v.size()+1)*sizeof(wchar_t)))!=ERROR_SUCCESS)ok=false;};
 put(L"scope",settings.all?L"all":L"selected");put(L"range",settings.range_all?L"all":L"selected");put(L"text",settings.text?L"1":L"0");put(L"dialogue",settings.dialogue?L"1":L"0");put(L"srtrack",settings.srtrack?L"1":L"0");
 put(L"keep_ruby",settings.keep_ruby?L"1":L"0");put(L"keep_emoji",settings.keep_emoji?L"1":L"0");put(L"reflect_timing",settings.reflect_timing?L"1":L"0");put(L"dialogue_script",settings.dialogue_script?L"1":L"0");put(L"dialogue_script_format",settings.dialogue_script_colon?L"colon":L"quote");put(L"merge_separator_enabled",settings.merge_separator_enabled?L"1":L"0");put(L"merge_separator",settings.merge_separator==MergeSeparator::half_space?L"half_space":settings.merge_separator==MergeSeparator::full_space?L"full_space":L"newline");put(L"simultaneous_order",settings.upper_layer_first?L"upper":L"lower");
 put(L"round_timing",settings.round_timing?L"1":L"0");put(L"offset_enabled",settings.offset_enabled?L"1":L"0");put(L"numbers",settings.numbers);put(L"names",settings.names);put(L"offset",settings.offset);put(L"caption_merge_duration",settings.merge_duration);put(L"caption_extension_duration",settings.extension_duration);put(L"gap_completion_duration",settings.gap_completion);put(L"round_interval",settings.round_interval);
 RegCloseKey(k);return ok;
}
static bool parse_layers(const std::wstring& input,std::set<int>& layers) {
 const wchar_t* p=input.c_str();auto spaces=[&](){while(*p && iswspace(*p))++p;};spaces(); if(!*p)return true;
 while(true){spaces();if(*p<L'0'||*p>L'9')return false;wchar_t* end;long a=wcstol(p,&end,10);p=end;spaces();long b=a;
  if(*p==L'-'){++p;spaces();if(*p<L'0'||*p>L'9')return false;b=wcstol(p,&end,10);p=end;spaces();}
  if(a<1||b<a||b>10000)return false;for(long n=a;n<=b;++n)layers.insert(int(n-1));
  if(!*p)return true;if(*p!=L',')return false;++p;
 }
}
static std::vector<std::wstring> split_names(const std::wstring& input) {
 std::vector<std::wstring> names;size_t p=0;
 while(p<input.size()){size_t end=input.find(L'\n',p);if(end==std::wstring::npos)end=input.size();
  auto s=input.substr(p,end-p);if(!s.empty()&&s.back()==L'\r')s.pop_back();if(!s.empty())names.push_back(s);p=end+1;}
 return names;
}
static constexpr int exporter_tab_id=1030;
static HWND output_target_page;
static HWND text_format_page;
static HWND time_format_page;
static HWND exporter_control(HWND dialog,int id){
 HWND control=GetDlgItem(dialog,id);if(control)return control;
 if(output_target_page&&(control=GetDlgItem(output_target_page,id)))return control;
 if(text_format_page&&(control=GetDlgItem(text_format_page,id)))return control;
 if(time_format_page&&(control=GetDlgItem(time_format_page,id)))return control;
 return nullptr;
}
static std::wstring get_text(HWND h,int id) {
 HWND c=exporter_control(h,id);int n=GetWindowTextLengthW(c);std::vector<wchar_t> b(size_t(n)+1);GetWindowTextW(c,b.data(),n+1);return b.data();
}
static bool is_checked(HWND dialog,int id){return SendMessageW(exporter_control(dialog,id),BM_GETCHECK,0,0)==BST_CHECKED;}
static void set_checked(HWND dialog,int id,bool checked){SendMessageW(exporter_control(dialog,id),BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);}
static void show_exporter_tab(HWND dialog,int tab){
 ShowWindow(output_target_page,tab==0?SW_SHOW:SW_HIDE);
 ShowWindow(text_format_page,tab==1?SW_SHOW:SW_HIDE);
 ShowWindow(time_format_page,tab==2?SW_SHOW:SW_HIDE);
}
static std::wstring format_seconds(int64_t milliseconds){
 const bool negative=milliseconds<0;const uint64_t value=negative?uint64_t(-milliseconds):uint64_t(milliseconds);
 wchar_t text[48]{};swprintf_s(text,L"%s%llu.%03llu",negative?L"-":L"",value/1000,value%1000);return text;
}
static void set_seconds_text(HWND h,int id,const std::wstring& value){
 int64_t milliseconds=0;SetWindowTextW(exporter_control(h,id),parse_offset(value,milliseconds)?format_seconds(milliseconds).c_str():value.c_str());
}
static void enable_scope(HWND h){BOOL enabled=is_checked(h,1011);EnableWindow(exporter_control(h,1001),enabled);EnableWindow(exporter_control(h,1012),enabled);}
static void enable_dialogue_script(HWND h){
 const BOOL enabled=is_checked(h,1055);
 EnableWindow(exporter_control(h,1056),enabled);
 EnableWindow(exporter_control(h,1057),enabled);
}
static void enable_merge_separator(HWND h){
 const BOOL enabled=is_checked(h,1058);
 for(const int id:{1059,1060,1061})EnableWindow(exporter_control(h,id),enabled);
}
static WNDPROC original_next_proc=nullptr;
static WNDPROC original_seconds_proc=nullptr;
static bool is_partial_seconds_input(const std::wstring& value){
 size_t decimal=value.find(L'.');
 if(decimal!=std::wstring::npos&&value.find(L'.',decimal+1)!=std::wstring::npos)return false;
 const size_t whole=decimal==std::wstring::npos?value.size():decimal;
 const size_t fractional=decimal==std::wstring::npos?0:value.size()-decimal-1;
 if(whole>6||fractional>3)return false;
 for(wchar_t c:value)if(c!=L'.'&&(c<L'0'||c>L'9'))return false;
 return true;
}
static std::wstring seconds_edit_candidate(HWND edit,const std::wstring& inserted){
 DWORD start=0,end=0;SendMessageW(edit,EM_GETSEL,reinterpret_cast<WPARAM>(&start),reinterpret_cast<LPARAM>(&end));
 const int length=GetWindowTextLengthW(edit);std::vector<wchar_t> buffer(size_t(length)+1);GetWindowTextW(edit,buffer.data(),length+1);
 const std::wstring value=buffer.data();
 return value.substr(0,start)+inserted+value.substr(end);
}
static LRESULT CALLBACK seconds_edit_proc(HWND edit,UINT msg,WPARAM w,LPARAM l){
 if(msg==WM_CHAR){
  if(w<0x20)return CallWindowProcW(original_seconds_proc,edit,msg,w,l);
  if((w>=L'0'&&w<=L'9')||w==L'.')return is_partial_seconds_input(seconds_edit_candidate(edit,std::wstring(1,wchar_t(w))))?CallWindowProcW(original_seconds_proc,edit,msg,w,l):0;
  return 0;
 }
 if(msg==WM_PASTE){
  if(!OpenClipboard(edit))return 0;
  HANDLE handle=GetClipboardData(CF_UNICODETEXT);const wchar_t* raw=handle?static_cast<const wchar_t*>(GlobalLock(handle)):nullptr;
  const bool valid=raw&&is_partial_seconds_input(seconds_edit_candidate(edit,raw));
  if(raw)GlobalUnlock(handle);CloseClipboard();
  return valid?CallWindowProcW(original_seconds_proc,edit,msg,w,l):0;
 }
 return CallWindowProcW(original_seconds_proc,edit,msg,w,l);
}
static LRESULT CALLBACK next_button_proc(HWND button,UINT msg,WPARAM w,LPARAM l){
 if(msg==WM_GETDLGCODE && l && reinterpret_cast<MSG*>(l)->message==WM_KEYDOWN && w==VK_RETURN)
  return CallWindowProcW(original_next_proc,button,msg,w,l)|DLGC_WANTMESSAGE;
 if((msg==WM_KEYDOWN||msg==WM_KEYUP||msg==WM_CHAR)&&w==VK_RETURN)return 0;
 return CallWindowProcW(original_next_proc,button,msg,w,l);
}
static INT_PTR CALLBACK exporter_page(HWND page,UINT msg,WPARAM w,LPARAM lParam){
 if(msg==WM_COMMAND)return SendMessageW(GetParent(page),msg,w,lParam);
 return FALSE;
}
struct ExportResultDialogData {
 const std::wstring* srt_text;
 const std::wstring* output_path;
 const std::wstring* diagnostic_text;
};
static HWND export_result_srt_page;
static HWND export_result_diagnostic_page;
static void set_result_list(HWND list,const std::wstring& text){
 SendMessageW(list,LB_RESETCONTENT,0,0);
 size_t start=0;
 while(start<text.size()){
  size_t end=text.find(L'\n',start);if(end==std::wstring::npos)end=text.size();
  size_t line_end=end;if(line_end>start&&text[line_end-1]==L'\r')--line_end;
  const std::wstring line=text.substr(start,line_end-start);
  SendMessageW(list,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(line.c_str()));
  if(end==text.size())break;start=end+1;
 }
}
static void show_export_result_tab(HWND h,int tab){
 const auto* data=reinterpret_cast<const ExportResultDialogData*>(GetWindowLongPtrW(h,GWLP_USERDATA));
 const bool show_srt=tab==0;
 const bool saved=data&&data->srt_text&&data->output_path;
 ShowWindow(export_result_srt_page,show_srt?SW_SHOW:SW_HIDE);
 ShowWindow(export_result_diagnostic_page,show_srt?SW_HIDE:SW_SHOW);
 EnableWindow(GetDlgItem(h,3003),saved);
 if(show_srt){
  const std::wstring text=saved?*data->srt_text:L"SRTは出力されませんでした。";
  set_result_list(GetDlgItem(export_result_srt_page,3001),text);
 }else{
  const std::wstring text=data&&data->diagnostic_text?*data->diagnostic_text:L"";
  set_result_list(GetDlgItem(export_result_diagnostic_page,3001),text);
 }
}
static INT_PTR CALLBACK exporter_result_page(HWND page,UINT msg,WPARAM w,LPARAM l){
 if(msg==WM_COMMAND)return SendMessageW(GetParent(page),msg,w,l);
 return FALSE;
}
static INT_PTR CALLBACK exporter_result_dialog(HWND h,UINT msg,WPARAM w,LPARAM l){
 if(msg==WM_INITDIALOG){
  SetWindowLongPtrW(h,GWLP_USERDATA,l);
  HWND tabs=GetDlgItem(h,3000);TCITEMW item{};item.mask=TCIF_TEXT;
  item.pszText=const_cast<LPWSTR>(L"出力結果");SendMessageW(tabs,TCM_INSERTITEMW,0,reinterpret_cast<LPARAM>(&item));
  item.pszText=const_cast<LPWSTR>(L"診断ログ");SendMessageW(tabs,TCM_INSERTITEMW,1,reinterpret_cast<LPARAM>(&item));
  export_result_srt_page=CreateDialogParamW(module_handle,MAKEINTRESOURCEW(108),h,exporter_result_page,0);
  export_result_diagnostic_page=CreateDialogParamW(module_handle,MAKEINTRESOURCEW(109),h,exporter_result_page,0);
  RECT area{};GetClientRect(tabs,&area);TabCtrl_AdjustRect(tabs,FALSE,&area);MapWindowPoints(tabs,h,reinterpret_cast<POINT*>(&area),2);
  const int page_width=area.right-area.left,page_height=area.bottom-area.top;
  SetWindowPos(export_result_srt_page,HWND_TOP,area.left,area.top,page_width,page_height,SWP_NOACTIVATE);
  SetWindowPos(export_result_diagnostic_page,HWND_TOP,area.left,area.top,page_width,page_height,SWP_NOACTIVATE);
  TabCtrl_SetCurSel(tabs,0);show_export_result_tab(h,0);
  return TRUE;
 }
 if(msg==WM_NOTIFY){const auto* notification=reinterpret_cast<const NMHDR*>(l);if(notification&&notification->idFrom==3000&&notification->code==TCN_SELCHANGE){show_export_result_tab(h,TabCtrl_GetCurSel(GetDlgItem(h,3000)));return TRUE;}}
 if(msg==WM_COMMAND&&LOWORD(w)==3002){
  if(!copy_diagnostic_report(h))MessageBoxW(h,L"診断情報をクリップボードへコピーできませんでした。",L"SRTrack Exporter",MB_ICONWARNING);
  return TRUE;
 }
 if(msg==WM_COMMAND&&LOWORD(w)==3003){
  const auto* data=reinterpret_cast<const ExportResultDialogData*>(GetWindowLongPtrW(h,GWLP_USERDATA));
  if(!data||!data->output_path||reinterpret_cast<INT_PTR>(ShellExecuteW(h,L"open",data->output_path->c_str(),nullptr,nullptr,SW_SHOWNORMAL))<=32)MessageBoxW(h,L"SRTファイルを開けませんでした。",L"SRTrack Exporter",MB_ICONWARNING);
  return TRUE;
 }
 if((msg==WM_COMMAND&&LOWORD(w)==IDOK)||msg==WM_CLOSE){export_result_srt_page=nullptr;export_result_diagnostic_page=nullptr;EndDialog(h,IDOK);return TRUE;}
 return FALSE;
}
static void show_export_result(HWND owner,const std::wstring* srt_text,const std::wstring* output_path,const std::wstring& diagnostic_text){
 ExportResultDialogData data{srt_text,output_path,&diagnostic_text};
 DialogBoxParamW(module_handle,MAKEINTRESOURCEW(105),owner,exporter_result_dialog,reinterpret_cast<LPARAM>(&data));
}
static void show_export_failure(HWND owner,size_t diagnostic_start){
 MessageBoxW(owner,L"SRTファイルを出力できませんでした。",L"SRTrack Exporter",MB_ICONERROR);
 const std::wstring diagnostic_text=format_diagnostics_since(diagnostic_start);
 show_export_result(owner,nullptr,nullptr,diagnostic_text);
}
static INT_PTR CALLBACK dialog(HWND h,UINT msg,WPARAM w,LPARAM lParam) {
 if(msg==WM_INITDIALOG){
  HWND tabs=GetDlgItem(h,exporter_tab_id);TCITEMW item{};item.mask=TCIF_TEXT;item.pszText=const_cast<LPWSTR>(L"出力対象");SendMessageW(tabs,TCM_FIRST+62,0,reinterpret_cast<LPARAM>(&item));item.pszText=const_cast<LPWSTR>(L"テキストの整形");SendMessageW(tabs,TCM_FIRST+62,1,reinterpret_cast<LPARAM>(&item));item.pszText=const_cast<LPWSTR>(L"時間の整形");SendMessageW(tabs,TCM_FIRST+62,2,reinterpret_cast<LPARAM>(&item));
  output_target_page=CreateDialogParamW(module_handle,MAKEINTRESOURCEW(103),h,exporter_page,0);text_format_page=CreateDialogParamW(module_handle,MAKEINTRESOURCEW(104),h,exporter_page,0);time_format_page=CreateDialogParamW(module_handle,MAKEINTRESOURCEW(110),h,exporter_page,0);RECT area{};GetClientRect(tabs,&area);TabCtrl_AdjustRect(tabs,FALSE,&area);MapWindowPoints(tabs,h,reinterpret_cast<POINT*>(&area),2);const int page_width=area.right-area.left,page_height=area.bottom-area.top;SetWindowPos(output_target_page,HWND_TOP,area.left,area.top,page_width,page_height,SWP_NOACTIVATE);SetWindowPos(text_format_page,HWND_TOP,area.left,area.top,page_width,page_height,SWP_NOACTIVATE);SetWindowPos(time_format_page,HWND_TOP,area.left,area.top,page_width,page_height,SWP_NOACTIVATE);TabCtrl_SetCurSel(tabs,0);show_exporter_tab(h,0);
  set_checked(h,1010,settings.all);set_checked(h,1011,!settings.all);set_checked(h,1018,settings.range_all);set_checked(h,1019,!settings.range_all);set_checked(h,1013,settings.text);set_checked(h,1014,settings.dialogue);set_checked(h,1017,settings.srtrack);set_checked(h,1021,settings.keep_ruby);set_checked(h,1022,settings.keep_emoji);set_checked(h,1025,settings.reflect_timing);set_checked(h,1055,settings.dialogue_script);set_checked(h,1056,!settings.dialogue_script_colon);set_checked(h,1057,settings.dialogue_script_colon);set_checked(h,1058,settings.merge_separator_enabled);set_checked(h,1059,settings.merge_separator==MergeSeparator::newline);set_checked(h,1060,settings.merge_separator==MergeSeparator::half_space);set_checked(h,1061,settings.merge_separator==MergeSeparator::full_space);set_checked(h,1023,settings.upper_layer_first);set_checked(h,1024,!settings.upper_layer_first);set_checked(h,1028,settings.round_timing);set_checked(h,1054,settings.offset_enabled);
  SetWindowTextW(exporter_control(h,1001),settings.numbers.c_str());SetWindowTextW(exporter_control(h,1012),settings.names.c_str());set_seconds_text(h,1002,settings.offset);set_seconds_text(h,1016,settings.merge_duration);set_seconds_text(h,1052,settings.extension_duration);set_seconds_text(h,1027,settings.gap_completion);set_seconds_text(h,1029,settings.round_interval);
  for(const int id:{1016,1052,1027,1029}){const auto previous=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(exporter_control(h,id),GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(seconds_edit_proc)));if(!original_seconds_proc)original_seconds_proc=previous;}
  original_next_proc=reinterpret_cast<WNDPROC>(SetWindowLongPtrW(GetDlgItem(h,1020),GWLP_WNDPROC,reinterpret_cast<LONG_PTR>(next_button_proc)));enable_scope(h);enable_dialogue_script(h);enable_merge_separator(h);return TRUE;}
 if(msg==WM_NOTIFY){const auto* notification=reinterpret_cast<const NMHDR*>(lParam);if(notification&&notification->idFrom==exporter_tab_id&&notification->code==TCN_SELCHANGE){show_exporter_tab(h,TabCtrl_GetCurSel(GetDlgItem(h,exporter_tab_id)));return TRUE;}}
 if(msg==WM_COMMAND&&(LOWORD(w)==1010||LOWORD(w)==1011)){enable_scope(h);return TRUE;}
 if(msg==WM_COMMAND&&LOWORD(w)==1055){enable_dialogue_script(h);return TRUE;}
 if(msg==WM_COMMAND&&LOWORD(w)==1058){enable_merge_separator(h);return TRUE;}
 if(msg==WM_COMMAND&&LOWORD(w)==IDOK)return TRUE;
 if(msg==WM_COMMAND&&LOWORD(w)==1020&&HIWORD(w)==BN_CLICKED){Settings next=settings;next.all=is_checked(h,1010);next.range_all=is_checked(h,1018);next.text=is_checked(h,1013);next.dialogue=is_checked(h,1014);
  next.numbers=get_text(h,1001);next.names=get_text(h,1012);next.offset=get_text(h,1002);next.merge_duration=get_text(h,1016);next.extension_duration=get_text(h,1052);next.gap_completion=get_text(h,1027);next.round_interval=get_text(h,1029);next.srtrack=is_checked(h,1017);next.keep_ruby=is_checked(h,1021);next.keep_emoji=is_checked(h,1022);next.reflect_timing=is_checked(h,1025);next.dialogue_script=is_checked(h,1055);next.dialogue_script_colon=is_checked(h,1057);next.merge_separator_enabled=is_checked(h,1058);next.merge_separator=is_checked(h,1060)?MergeSeparator::half_space:is_checked(h,1061)?MergeSeparator::full_space:MergeSeparator::newline;next.upper_layer_first=is_checked(h,1023);next.round_timing=is_checked(h,1028);next.offset_enabled=is_checked(h,1054);
  std::set<int> nums;int64_t off,merge,extension,gap,round_interval;
  if(!next.text&&!next.dialogue&&!next.srtrack){MessageBoxW(h,L"対象オブジェクトを1つ以上選んでください。",L"入力エラー",MB_ICONWARNING);return TRUE;}
  if(!next.all&&(!parse_layers(next.numbers,nums)||(nums.empty()&&split_names(next.names).empty()))){MessageBoxW(h,L"レイヤー番号または名前を指定してください。番号の例: 3, 5, 8-10",L"入力エラー",MB_ICONWARNING);return TRUE;}
  if(!parse_offset(next.offset,off)||!parse_offset(next.merge_duration,merge)||!parse_offset(next.extension_duration,extension)||!parse_offset(next.gap_completion,gap)||!parse_offset(next.round_interval,round_interval)||merge<0||extension<0||gap<0||round_interval<0){MessageBoxW(h,L"秒数は小数点以下3桁までです。字幕結合時間、字幕延長時間、空白補完時間、クオンタイズは0.000秒以上にしてください。",L"入力エラー",MB_ICONWARNING);return TRUE;}
  next.offset=format_seconds(off);next.merge_duration=format_seconds(merge);next.extension_duration=format_seconds(extension);next.gap_completion=format_seconds(gap);next.round_interval=format_seconds(round_interval);
  settings=next;if(!save_settings())MessageBoxW(h,L"設定を保存できませんでした。今回の出力は続行できます。",L"設定保存",MB_ICONWARNING);EndDialog(h,IDOK);return TRUE;}
 if((msg==WM_COMMAND&&LOWORD(w)==IDCANCEL)||msg==WM_CLOSE){EndDialog(h,IDCANCEL);return TRUE;}return FALSE;
}
static std::string decode_value(const char* raw){std::string out;for(size_t i=0;raw[i];++i){if(raw[i]=='\\'&&raw[i+1]){char n=raw[i+1];if(n=='n'){out+='\n';++i;continue;}if(n=='r'){++i;continue;}if(n=='\\'){out+='\\';++i;continue;}}out+=raw[i];}return out;}
static bool empty_text(const std::string& s){return s.find_first_not_of(" \t\r\n")==std::string::npos;}
static bool dialogue_script_decoration(const std::string* character_id,TimingTextDecoration& decoration){
 if(!settings.dialogue_script||!character_id||empty_text(*character_id))return false;
 if(settings.dialogue_script_colon){decoration.prefix=*character_id+"：";decoration.suffix.clear();}
 else{decoration.prefix=*character_id+"「";decoration.suffix="」";}
 return true;
}
static std::string decorate_dialogue_text(const std::string& text,const TimingTextDecoration& decoration){
 return decoration.prefix+text+decoration.suffix;
}
static std::string merge_separator_text(){
 if(!settings.merge_separator_enabled)return {};
 switch(settings.merge_separator){
 case MergeSeparator::half_space:return " ";
 case MergeSeparator::full_space:return "　";
 case MergeSeparator::newline:return "\n";
 }
 return {};
}
static bool write_file(const wchar_t* path,const std::string& bytes){HANDLE f=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return false;DWORD n=0;bool ok=bytes.size()<=MAXDWORD&&WriteFile(f,bytes.data(),DWORD(bytes.size()),&n,nullptr)&&n==bytes.size();if(!CloseHandle(f))ok=false;return ok;}
static bool read_file(const wchar_t* path,std::string& bytes,size_t max_bytes=16*1024*1024){HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(f==INVALID_HANDLE_VALUE)return false;LARGE_INTEGER size{};bool ok=GetFileSizeEx(f,&size)&&size.QuadPart>=0&&static_cast<unsigned long long>(size.QuadPart)<=max_bytes; if(ok){bytes.resize(size_t(size.QuadPart));DWORD n=0;ok=bytes.empty()|| (ReadFile(f,bytes.data(),DWORD(bytes.size()),&n,nullptr)&&n==bytes.size());}CloseHandle(f);return ok;}
static bool utf8_to_wide(const std::string& input,std::wstring& output){if(input.empty()){output.clear();return true;}int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),nullptr,0);if(!n)return false;output.resize(n);return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,input.data(),int(input.size()),output.data(),n)==n;}
static bool find_scene_output_file(const std::string& project,int scene_id,std::string& output_file){
 const std::string section="[scene."+std::to_string(scene_id)+"]";bool in_scene=false;size_t pos=0;
 while(pos<=project.size()){size_t end=project.find('\n',pos);if(end==std::string::npos)end=project.size();size_t line_end=end;if(line_end>pos&&project[line_end-1]=='\r')--line_end;std::string line=project.substr(pos,line_end-pos);
  if(!line.empty()&&line.front()=='['&&line.back()==']')in_scene=line==section;
  else if(in_scene&&line.rfind("output.file=",0)==0){output_file=line.substr(12);return !output_file.empty();}
  if(end==project.size())break;pos=end+1;
 }return false;
}
static bool suggested_srt_path(EDIT_SECTION* edit,std::wstring& output){
 if(!edit||!edit->info||!export_edit_handle||!edit->get_project_file)return false;PROJECT_FILE* project=edit->get_project_file(export_edit_handle);if(!project||!project->get_project_file_path)return false;LPCWSTR raw_path=project->get_project_file_path();if(!raw_path||!*raw_path)return false;std::wstring project_path=raw_path;std::string bytes;if(!read_file(project_path.c_str(),bytes,64*1024*1024))return false;std::string saved_output;if(!find_scene_output_file(bytes,edit->info->scene_id,saved_output)||!utf8_to_wide(saved_output,output)||output.empty())return false;
 size_t slash=output.find_last_of(L"\\/");size_t dot=output.find_last_of(L'.');if(dot==std::wstring::npos||(slash!=std::wstring::npos&&dot<slash))output+=L".srt";else output.replace(dot,std::wstring::npos,L".srt");return true;
}
enum class SrtrackObjectKind { none, video_bound, fix, text };
struct SrtrackEffect { SrtrackObjectKind kind=SrtrackObjectKind::none; const wchar_t* name=nullptr; };
static SrtrackEffect find_srtrack_effect(EDIT_SECTION* edit,OBJECT_HANDLE object){
 if(edit->count_object_effect(object,L"SRTrackObject(fix)")>0)return {SrtrackObjectKind::fix,L"SRTrackObject(fix)"};
 if(edit->count_object_effect(object,L"SRTrackObject(txt)")>0)return {SrtrackObjectKind::text,L"SRTrackObject(txt)"};
 if(edit->count_object_effect(object,L"SRTrackObject")>0)return {SrtrackObjectKind::video_bound,L"SRTrackObject"};
 return {};
}
static bool get_object_item_string(EDIT_SECTION* edit,OBJECT_HANDLE object,const wchar_t* effect,const wchar_t* item,std::string& value,bool decode_escapes=true){
 const char* raw=edit->get_object_item_value(object,effect,item);
 if(!raw)return false;
 // The SDK invalidates raw on the next string-returning API call.  Copy before
 // asking for any other Object value.
 value=decode_escapes?decode_value(raw):raw;
 return true;
}
static bool parse_number(const std::string& input,double& output){char* end=nullptr;output=std::strtod(input.c_str(),&end);return end&&*end=='\0'&&std::isfinite(output);}
static bool parse_check(const std::string& input,bool& output){if(input=="1"||input=="true"){output=true;return true;}if(input=="0"||input=="false"){output=false;return true;}return false;}
static bool parse_first_number(const std::string& input,double& output){const size_t comma=input.find(',');return parse_number(input.substr(0,comma),output);}
struct VideoPlayback { double position=0, speed=0; bool loop=false; };
static bool read_video_playback(EDIT_SECTION* edit,OBJECT_HANDLE object,VideoPlayback& playback){
 std::string range,loop_value;
 if(!get_object_item_string(edit,object,L"動画ファイル",L"再生位置",range))return false;
 get_object_item_string(edit,object,L"動画ファイル",L"ループ再生",loop_value);
 if(!loop_value.empty()&&!parse_check(loop_value,playback.loop))return false;
 return parse_first_number(range,playback.position)&&playback.position>=0;
}
static bool read_video_speed_at(EDIT_SECTION* edit,OBJECT_HANDLE object,int frame,double& speed){
 if(edit->get_object_track_value&&edit->get_object_track_value(object,L"動画ファイル",L"再生速度",frame,&speed)&&std::isfinite(speed)&&speed>0)return true;
 std::string speed_value;
 return get_object_item_string(edit,object,L"動画ファイル",L"再生速度",speed_value)&&parse_number(speed_value,speed)&&speed>0;
}
static bool read_fixed_playback(EDIT_SECTION* edit,OBJECT_HANDLE object,const wchar_t* effect,VideoPlayback& playback){
 std::string position_value,speed_value,loop_value;
 if(!get_object_item_string(edit,object,effect,L"再生位置",position_value)||!get_object_item_string(edit,object,effect,L"再生速度",speed_value)||!get_object_item_string(edit,object,effect,L"ループ再生",loop_value))return false;
 return parse_number(position_value,playback.position)&&parse_number(speed_value,playback.speed)&&parse_check(loop_value,playback.loop)&&playback.position>=0&&playback.speed>0;
}
static bool read_source_duration(EDIT_SECTION* edit,OBJECT_HANDLE object,const wchar_t* effect,int64_t& duration){
 std::string value;double seconds=0;
 if(!get_object_item_string(edit,object,effect,L"全長",value)||!parse_number(value,seconds)||seconds<0)return false;
 duration=int64_t(std::llround(seconds*1000));
 return true;
}
struct ExportDiagnostics { int warnings=0; int errors=0; };
static const wchar_t* diagnostic_object_name(const wchar_t* object_kind){
 if(!object_kind)return L"";
 if(wcscmp(object_kind,L"SRTrackObject")==0)return L"SRTrack Object";
 if(wcscmp(object_kind,L"SRTrackObject(fix)")==0)return L"SRTrack Object (fix)";
 if(wcscmp(object_kind,L"SRTrackObject(txt)")==0)return L"SRTrack Object (txt)";
 return object_kind;
}
static void export_diagnostic(ExportDiagnostics& diagnostics,DiagnosticSeverity severity,
                              const wchar_t* code,const std::wstring& message,
                              const std::wstring& result,const wchar_t* object_kind,
                              const OBJECT_LAYER_FRAME* location=nullptr){
 if(severity==DiagnosticSeverity::warning)++diagnostics.warnings;
 if(severity==DiagnosticSeverity::error)++diagnostics.errors;
 add_diagnostic(severity,L"Exporter",code,message,result,diagnostic_object_name(object_kind),
                location?location->layer:-1,location?location->start:-1,location?location->end:-1);
}
static bool read_srt_source(EDIT_SECTION* edit,OBJECT_HANDLE object,const wchar_t* effect,const OBJECT_LAYER_FRAME& location,std::vector<SrtCaption>& parsed,ExportDiagnostics& diagnostics){
 std::string file_value;if(!get_object_item_string(edit,object,effect,L"SRT ファイル",file_value,false)){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-SRT-SETTING",L"SRTファイルの設定を取得できません。",L"該当オブジェクトを除外しました。",effect,&location);return false;}std::wstring file;if(!utf8_to_wide(file_value,file)||file.empty()){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-SRT-PATH",L"SRTファイルのパスが不正または未指定です。",L"該当オブジェクトを除外しました。",effect,&location);return false;}std::string bytes;if(!read_file(file.c_str(),bytes)){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-SRT-READ",L"指定された SRTファイルを読み込めません。",L"該当オブジェクトを除外しました。",effect,&location);return false;}size_t rejected=0;parsed=parse_srt(bytes,&rejected);if(rejected)export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-SRT-PARSE",L"SRT内に不正な字幕区間があります。",L"該当区間を除外しました。",effect,&location);return true;
}
struct UpperVideoSegment { OBJECT_HANDLE object=nullptr; OBJECT_LAYER_FRAME location{}; };
struct SelectedVideoSegment { OBJECT_HANDLE object=nullptr; OBJECT_LAYER_FRAME location{}; int start=0,end=0; };
struct VideoTimingSection { int start=0,end=0; double source_start=0,speed=0; };

static std::vector<UpperVideoSegment> collect_upper_video_segments(EDIT_SECTION* edit,const OBJECT_LAYER_FRAME& location){
 std::vector<UpperVideoSegment> videos;
 for(int layer=location.layer-1;layer>=0;--layer){
  int probe=location.start;
  while(probe<=location.end){
   OBJECT_HANDLE candidate=edit->find_object(layer,probe);
   if(!candidate)break;
   const auto candidate_location=edit->get_object_layer_frame(candidate);
   if(candidate_location.layer!=layer||candidate_location.end<probe||candidate_location.end==INT_MAX)break;
   if(candidate_location.start>location.end)break;
   if(edit->count_object_effect(candidate,L"動画ファイル")>0)videos.push_back({candidate,candidate_location});
   probe=candidate_location.end+1;
  }
 }
 return videos;
}

static std::vector<SelectedVideoSegment> select_nearest_upper_videos(const std::vector<UpperVideoSegment>& videos,const OBJECT_LAYER_FRAME& location){
 std::vector<int> boundaries{location.start,location.end+1};
 for(const auto& video:videos){
  boundaries.push_back(std::max(location.start,video.location.start));
  boundaries.push_back(std::min(location.end+1,video.location.end+1));
 }
 std::sort(boundaries.begin(),boundaries.end());
 boundaries.erase(std::unique(boundaries.begin(),boundaries.end()),boundaries.end());
 std::vector<SelectedVideoSegment> selected;
 for(size_t i=0;i+1<boundaries.size();++i){
  const int start=boundaries[i],end=boundaries[i+1];
  if(end<=start)continue;
  const UpperVideoSegment* nearest=nullptr;
  for(const auto& video:videos)if(video.location.start<=start&&video.location.end>=start&&(!nearest||video.location.layer>nearest->location.layer))nearest=&video;
  if(!selected.empty()&&selected.back().object==(nearest?nearest->object:nullptr)&&selected.back().end==start){selected.back().end=end;continue;}
  selected.push_back({nearest?nearest->object:nullptr,nearest?nearest->location:OBJECT_LAYER_FRAME{},start,end});
 }
 return selected;
}

static bool build_video_timing_sections(EDIT_SECTION* edit,OBJECT_HANDLE object,const OBJECT_LAYER_FRAME& location,
                                        const VideoPlayback& playback,int rate,int scale,
                                        std::vector<VideoTimingSection>& sections){
 std::vector<int> boundaries{location.start,location.end+1};
 const int count=edit->get_object_section_num?edit->get_object_section_num(object):1;
 if(count<1)return false;
 for(int section=1;section<count;++section){
  const int frame=edit->get_object_section_frame(object,section);
  if(frame<=location.start||frame>location.end)return false;
  boundaries.push_back(frame);
 }
 std::sort(boundaries.begin(),boundaries.end());
 boundaries.erase(std::unique(boundaries.begin(),boundaries.end()),boundaries.end());
 double source_start=playback.position*1000.0;
 for(size_t i=0;i+1<boundaries.size();++i){
  const int start=boundaries[i],end=boundaries[i+1];
  double speed=0;
  if(end<=start||!read_video_speed_at(edit,object,start,speed))return false;
  sections.push_back({start,end,source_start,speed/100.0});
  source_start+=speed/100.0*(frame_milliseconds(end,rate,scale)-frame_milliseconds(start,rate,scale));
 }
 return !sections.empty();
}

static void append_video_bound_srt(EDIT_SECTION* edit,OBJECT_HANDLE object,const OBJECT_LAYER_FRAME& location,const wchar_t* effect,const std::vector<SrtCaption>& parsed,int64_t source_duration,int rate,int scale,std::vector<SourceTimedCaption>& sources,size_t& order,ExportDiagnostics& diagnostics){
 if(location.layer<=0){export_diagnostic(diagnostics,DiagnosticSeverity::info,L"EXP-VIDEO-MISSING",L"SRTrack Objectの上側に参照可能な動画オブジェクトがない区間があります。",L"該当区間を除外しました。",effect,&location);return;}
 const auto videos=collect_upper_video_segments(edit,location);
 const auto selected=select_nearest_upper_videos(videos,location);
 for(const auto& segment:selected){
  if(!segment.object){
   export_diagnostic(diagnostics,DiagnosticSeverity::info,L"EXP-VIDEO-MISSING",L"SRTrack Objectの上側に参照可能な動画オブジェクトがない区間があります。",L"該当区間を除外しました。",effect,&location);
   continue;
  }
  VideoPlayback playback;if(!read_video_playback(edit,segment.object,playback)){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-VIDEO-PLAYBACK",L"参照動画の再生設定を取得できません。",L"該当区間を除外しました。",effect,&location);continue;}
  if(playback.loop&&source_duration<=0){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-VIDEO-LOOP-DURATION",L"全長が不正です。ループ再生を処理できません。",L"該当区間を除外しました。",effect,&location);continue;}
  std::vector<VideoTimingSection> timing;
  if(!build_video_timing_sections(edit,segment.object,segment.location,playback,rate,scale,timing)){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-VIDEO-PLAYBACK",L"参照動画の再生設定を取得できません。",L"該当区間を除外しました。",effect,&location);continue;}
  const bool midpoint_timing=timing.size()>1;
  bool first_output=true;
  for(const auto& section:timing){
   const int start=std::max(segment.start,section.start),end=std::min(segment.end,section.end);
   if(end<=start)continue;
   const int64_t section_start=frame_milliseconds(section.start,rate,scale);
   const int64_t scene_start=frame_milliseconds(start,rate,scale),scene_end=frame_milliseconds(end,rate,scale);
   const double source_start=section.source_start+section.speed*(scene_start-section_start);
   const double source_end=section.source_start+section.speed*(scene_end-section_start);
   std::vector<TimedBlock> mapped;
   if(!midpoint_timing){
    mapped=map_video_bound_srt_segment(parsed,scene_start,scene_end,section_start,int64_t(std::llround(section.source_start)),section.speed,playback.loop,source_duration);
   }else if(playback.loop){
    mapped=map_looped_srt_starts_to_scene(parsed,scene_start,frame_milliseconds(segment.end,rate,scale),source_start,source_end,source_duration,section.speed,first_output);
   }else{
    mapped=map_srt_starts_to_scene(parsed,scene_start,frame_milliseconds(segment.end,rate,scale),source_start,source_end,section.speed,first_output);
   }
   for(auto& block:mapped)sources.push_back({block.start,block.end,std::move(block.text),location.layer,order++});
   first_output=false;
  }
 }
}
static void append_fixed_srt(EDIT_SECTION* edit,OBJECT_HANDLE object,const OBJECT_LAYER_FRAME& location,const wchar_t* effect,const std::vector<SrtCaption>& parsed,int64_t source_duration,int rate,int scale,std::vector<SourceTimedCaption>& sources,size_t& order,ExportDiagnostics& diagnostics){
 VideoPlayback playback;if(!read_fixed_playback(edit,object,effect,playback)){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-FIX-PLAYBACK",L"SRTrack Object (fix) の再生設定を取得できません。",L"該当オブジェクトを除外しました。",effect,&location);return;}
 if(playback.loop&&source_duration<=0){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-FIX-LOOP-DURATION",L"全長が不正です。ループ再生を処理できません。",L"該当オブジェクトを除外しました。",effect,&location);return;}
 const int64_t scene_start=frame_milliseconds(location.start,rate,scale),scene_end=frame_milliseconds(location.end+1,rate,scale);
 auto mapped=map_video_bound_srt_segment(parsed,scene_start,scene_end,scene_start,int64_t(std::llround(playback.position*1000)),playback.speed/100,playback.loop,source_duration);
 for(auto& block:mapped)sources.push_back({block.start,block.end,std::move(block.text),location.layer,order++});
}
static bool append_txt_source(EDIT_SECTION* edit,OBJECT_HANDLE object,const OBJECT_LAYER_FRAME& location,const wchar_t* effect,std::vector<SourceTimedCaption>& sources,size_t& order){
 std::string text;if(!get_object_item_string(edit,object,effect,L"テキスト",text))return false;
 if(empty_text(text))return true;
 sources.push_back({frame_milliseconds(location.start,edit->info->rate,edit->info->scale),frame_milliseconds(location.end+1,edit->info->rate,edit->info->scale),std::move(text),location.layer,order++});
 return true;
}
static void append_text_source(EDIT_SECTION* edit,OBJECT_HANDLE object,const OBJECT_LAYER_FRAME& location,const wchar_t* effect,int layer,const std::string* character_id,std::vector<SourceTimedCaption>& sources,size_t& order,ExportDiagnostics& diagnostics){
 std::string raw_text;if(!get_object_item_string(edit,object,effect,L"テキスト",raw_text))return;
 const int64_t start=frame_milliseconds(location.start,edit->info->rate,edit->info->scale),end=frame_milliseconds(location.end+1,edit->info->rate,edit->info->scale);
 TimingTextDecoration decoration{};const bool decorate=dialogue_script_decoration(character_id,decoration);
 if(!settings.reflect_timing){std::string text=sanitize_aviutl_text(raw_text,settings.keep_ruby,settings.keep_emoji);if(!empty_text(text)){if(decorate)text=decorate_dialogue_text(text,decoration);sources.push_back({start,end,std::move(text),layer,order++});}return;}
 // The standard text object exposes this item.  Some external dialogue
 // objects do not; their documented-safe fallback is instantaneous display.
 double initial_speed=0;std::string speed_value;
 if(get_object_item_string(edit,object,effect,L"表示速度",speed_value)){double parsed=0;if(parse_number(speed_value,parsed)&&parsed>=0)initial_speed=parsed;}
 bool text_after_object_end=false;
 auto blocks=build_timing_controlled_text(raw_text,start,end,initial_speed,settings.keep_ruby,settings.keep_emoji,&text_after_object_end,decorate?&decoration:nullptr);
 if(text_after_object_end)export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-TIMING-OBJECT-END",L"待機・表示速度の計算後、表示がオブジェクト終端後となる区間があります。",L"該当区間を除外しました。",effect,&location);
 for(auto& block:blocks)if(!empty_text(block.text))sources.push_back({block.start,block.end,std::move(block.text),layer,order++});
}
static void export_subtitles(EDIT_SECTION* edit){
 const size_t diagnostic_start=snapshot_diagnostics().size();
 HWND owner=GetActiveWindow();if(!edit||!edit->info||edit->info->rate<=0||edit->info->scale<=0){add_diagnostic(DiagnosticSeverity::error,L"Exporter",L"EXP-SCENE-INFO",L"シーン情報を取得できません。",L"出力を中止しました。");show_export_failure(owner,diagnostic_start);return;}
 if(DialogBoxParamW(module_handle,MAKEINTRESOURCEW(101),owner,dialog,0)!=IDOK)return;
 ExportDiagnostics diagnostics;
 std::set<int> layers;std::vector<std::wstring> missing;
 if(settings.all){for(int i=0;i<=edit->info->layer_max;++i)layers.insert(i);}
 else {parse_layers(settings.numbers,layers);auto names=split_names(settings.names);std::vector<bool> found(names.size(),false);
  for(int i=0;i<=edit->info->layer_max;++i){LPCWSTR name=edit->get_layer_name(i);if(!name)continue;for(size_t j=0;j<names.size();++j)if(names[j]==name){layers.insert(i);found[j]=true;}}
  for(size_t j=0;j<names.size();++j)if(!found[j])missing.push_back(names[j]);}
 if(!missing.empty()){std::wstring message=L"次のレイヤー名が見つかりませんでした。\n";for(const auto& n:missing)message+=L"・"+n+L"\n";message+=L"\n見つかった対象で続行しますか？";if(MessageBoxW(owner,message.c_str(),L"SRTrack Exporter",MB_YESNO|MB_ICONWARNING)!=IDYES)return;export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-LAYER-NOT-FOUND",L"指定されたレイヤー名が見つかりません。",L"該当レイヤー名指定のみ無視しました。",L"");}
 const bool range_available=edit->info->select_range_start>=0&&edit->info->select_range_end>=edit->info->select_range_start;
 std::vector<SourceTimedCaption> sources;size_t source_order=0,caption_count=0,srt_count=0;
 for(int layer:layers){int pos=0;while(pos<=edit->info->frame_max){auto obj=edit->find_object(layer,pos);if(!obj)break;auto loc=edit->get_object_layer_frame(obj);if(loc.layer!=layer||loc.end<pos||loc.end==INT_MAX){export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-OBJECT-LOCATION",L"オブジェクトのタイムライン範囲を取得できません。",L"このレイヤーでは、該当オブジェクト以降を確認できませんでした。",L"",&loc);break;}
  const wchar_t* effect=nullptr;bool isdialogue=edit->count_object_effect(obj,L"セリフ準備@PSDToolKit")>0;const SrtrackEffect srtrack_effect=find_srtrack_effect(edit,obj);bool issrtrack=srtrack_effect.kind!=SrtrackObjectKind::none;
  if(isdialogue){if(settings.dialogue)effect=L"セリフ準備@PSDToolKit";}else if(settings.text&&edit->count_object_effect(obj,L"テキスト")>0)effect=L"テキスト";
  if(effect){std::string character_id;const std::string* dialogue_character_id=nullptr;if(isdialogue&&settings.dialogue_script&&get_object_item_string(edit,obj,effect,L"キャラクターID",character_id)&&!empty_text(character_id))dialogue_character_id=&character_id;const size_t before=sources.size();append_text_source(edit,obj,loc,effect,layer,dialogue_character_id,sources,source_order,diagnostics);if(sources.size()>before)++caption_count;else{std::string raw_text;if(!get_object_item_string(edit,obj,effect,L"テキスト",raw_text))export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-TEXT-READ",L"オブジェクトからテキスト情報を取得できません。",L"該当オブジェクトを除外しました。",effect,&loc);}}
  if(issrtrack&&settings.srtrack){
   if(srtrack_effect.kind==SrtrackObjectKind::text){const size_t before=sources.size();if(!append_txt_source(edit,obj,loc,srtrack_effect.name,sources,source_order))export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-TEXT-READ",L"オブジェクトからテキスト情報を取得できません。",L"該当オブジェクトを除外しました。",srtrack_effect.name,&loc);else if(sources.size()>before)++caption_count;}
   else {std::vector<SrtCaption> parsed;if(read_srt_source(edit,obj,srtrack_effect.name,loc,parsed,diagnostics)){int64_t source_duration=0;read_source_duration(edit,obj,srtrack_effect.name,source_duration);if(srtrack_effect.kind==SrtrackObjectKind::fix)append_fixed_srt(edit,obj,loc,srtrack_effect.name,parsed,source_duration,edit->info->rate,edit->info->scale,sources,source_order,diagnostics);else append_video_bound_srt(edit,obj,loc,srtrack_effect.name,parsed,source_duration,edit->info->rate,edit->info->scale,sources,source_order,diagnostics);++srt_count;}}
  }
  pos=loc.end+1;}}
  sources.erase(std::remove_if(sources.begin(),sources.end(),[](const SourceTimedCaption& source){return empty_text(source.text);}),sources.end());
  if(sources.empty()){add_diagnostic(DiagnosticSeverity::error,L"Exporter",L"EXP-CAPTION-EMPTY",L"字幕候補がありません。",L"出力を中止しました。");show_export_failure(owner,diagnostic_start);return;}
 int64_t offset=0,merge_duration=1000,extension_duration=1000,gap_completion=1000,round_interval=1000;parse_offset(settings.offset,offset);parse_offset(settings.merge_duration,merge_duration);parse_offset(settings.extension_duration,extension_duration);parse_offset(settings.gap_completion,gap_completion);parse_offset(settings.round_interval,round_interval);
 if(!settings.range_all){if(!range_available){export_diagnostic(diagnostics,DiagnosticSeverity::info,L"EXP-RANGE-FALLBACK",L"フレーム範囲選択が指定されていますが、範囲を取得できません。",L"シーン全体を出力しました。",L"");}else{sources=clip_and_rebase_sources(sources,frame_milliseconds(edit->info->select_range_start,edit->info->rate,edit->info->scale),frame_milliseconds(edit->info->select_range_end+1,edit->info->rate,edit->info->scale));if(sources.empty()){add_diagnostic(DiagnosticSeverity::error,L"Exporter",L"EXP-RANGE-EMPTY",L"選択したフレーム範囲に字幕候補がありません。",L"出力を中止しました。");show_export_failure(owner,diagnostic_start);return;}}}
 const auto separator=merge_separator_text();auto blocks=integrate_timeline(sources,settings.upper_layer_first ? SimultaneousOrder::upper_layer_first : SimultaneousOrder::lower_layer_first);blocks=merge_caption_blocks(blocks,merge_duration,separator);blocks=extend_caption_blocks(std::move(blocks),extension_duration);blocks=fill_short_gaps(std::move(blocks),gap_completion);if(settings.round_timing&&round_interval>0)blocks=round_timeline_to_time_boxes(std::move(blocks),round_interval,separator);size_t omitted=0,clamped=0;auto shifted=settings.offset_enabled?shift_timeline(blocks,offset,&omitted,&clamped):std::move(blocks);if(omitted>0)export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-OFFSET-OMIT",L"オフセットにより、終了時刻が動画開始前となる字幕があります。",L"該当字幕を除外しました。",L"");if(clamped>0)export_diagnostic(diagnostics,DiagnosticSeverity::info,L"EXP-OFFSET-CLAMP",L"オフセットにより、開始時刻が動画開始前となる字幕があります。",L"開始時刻を切り詰めて出力しました。",L"");const size_t zero_duration_count=static_cast<size_t>(std::count_if(shifted.begin(),shifted.end(),[](const TimedBlock& block){return block.start==block.end;}));auto output=render_srt(shifted);
 if(output.empty()){add_diagnostic(DiagnosticSeverity::error,L"Exporter",L"EXP-OFFSET-EMPTY",L"オフセット適用後に字幕候補がありません。",L"出力を中止しました。");show_export_failure(owner,diagnostic_start);return;}
 wchar_t path[32768]=L"subtitles.srt";std::wstring suggested_path;if(suggested_srt_path(edit,suggested_path)&&suggested_path.size()<std::size(path))wcscpy_s(path,suggested_path.c_str());OPENFILENAMEW ofn{};ofn.lStructSize=sizeof(ofn);ofn.hwndOwner=owner;ofn.lpstrFilter=L"SRT 字幕 (*.srt)\0*.srt\0\0";ofn.lpstrFile=path;ofn.nMaxFile=32768;ofn.lpstrDefExt=L"srt";ofn.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
 if(!GetSaveFileNameW(&ofn))return;if(!write_file(path,output)){add_diagnostic(DiagnosticSeverity::error,L"Exporter",L"EXP-FILE-WRITE",L"SRT ファイルを書き込めません。",L"出力を中止しました。");show_export_failure(owner,diagnostic_start);return;}if(zero_duration_count>0)export_diagnostic(diagnostics,DiagnosticSeverity::warning,L"EXP-ZERO-DURATION",L"最終出力結果に0秒長の字幕があります。",L"除外せず出力しました。",L"");
 const std::wstring result=L"対象: "+std::to_wstring(caption_count+srt_count)+L" 件、字幕: "+std::to_wstring(shifted.size())+L" 件、開始前のため除外: "+std::to_wstring(omitted)+L" 件、エラー: "+std::to_wstring(diagnostics.errors)+L" 件、警告: "+std::to_wstring(diagnostics.warnings)+L" 件";
 add_diagnostic(DiagnosticSeverity::info,L"Exporter",L"EXP-EXPORT-COMPLETE",L"SRTの出力が完了しました。",result);
 std::wstring srt_text;if(!utf8_to_wide(output,srt_text))srt_text=L"SRT本文を表示できませんでした。";
 const std::wstring output_path=path;
 const std::wstring diagnostic_text=format_diagnostics_since(diagnostic_start);
 show_export_result(owner,&srt_text,&output_path,diagnostic_text);
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID){if(reason==DLL_PROCESS_ATTACH){module_handle=instance;initialize_importer(instance);}return TRUE;}
extern "C" __declspec(dllexport) COMMON_PLUGIN_TABLE* GetCommonPluginTable(){static COMMON_PLUGIN_TABLE t{L"SRTrack",L"SRT 字幕の出力と同名 SRT の取込を支援します"};return &t;}
extern "C" __declspec(dllexport) void RegisterPlugin(HOST_APP_TABLE* host){INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_TAB_CLASSES};InitCommonControlsEx(&controls);load_settings();export_edit_handle=host->create_edit_handle();host->register_export_menu(L"SRTrack Exporter",export_subtitles);register_importer(host);}

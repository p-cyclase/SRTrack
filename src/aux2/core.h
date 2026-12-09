#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cwctype>
#include <set>
#include <sstream>
#include <string>
#include <vector>

struct Caption { int layer; int start; int end; std::string text; }; // end exclusive
struct Block { int start; int end; std::string text; };
struct TimedBlock {
    int64_t start, end;
    std::string text;
};
struct SrtCaption { int64_t start, end; std::string text; size_t order; };
enum class SimultaneousOrder { upper_layer_first, lower_layer_first };
struct SourceTimedCaption {
    int64_t start, end;
    std::string text;
    // Smaller layer numbers are visually higher in AviUtl2.  Equal-start
    // events are processed from Layer 1 downward; this is not winner-takes-all.
    int layer = 0;
    size_t order = 0;
};

inline bool parse_srt_timestamp(const std::string& value, int64_t& result) {
    size_t p = 0;
    while (p < value.size() && (value[p] == ' ' || value[p] == '\t')) ++p;
    auto number = [&](size_t digits, int64_t& out) {
        if (p + digits > value.size()) return false;
        out = 0;
        for (size_t i = 0; i < digits; ++i) {
            if (value[p + i] < '0' || value[p + i] > '9') return false;
            out = out * 10 + value[p + i] - '0';
        }
        p += digits;
        return true;
    };
    int64_t h = 0, m = 0, s = 0, ms = 0;
    size_t hour_start = p;
    while (p < value.size() && value[p] >= '0' && value[p] <= '9') ++p;
    if (p == hour_start || p >= value.size() || value[p++] != ':') return false;
    for (size_t i = hour_start; i < p - 1; ++i) h = h * 10 + value[i] - '0';
    if (!number(2, m) || p >= value.size() || value[p++] != ':' || !number(2, s) || p >= value.size() || (value[p] != ',' && value[p] != '.')) return false;
    ++p;
    const size_t fraction_start = p;
    while (p < value.size() && value[p] >= '0' && value[p] <= '9') ++p;
    const size_t fraction_length = p - fraction_start;
    if (fraction_length == 0 || fraction_length > 3 || m > 59 || s > 59) return false;
    for (size_t i = fraction_start; i < p; ++i) ms = ms * 10 + value[i] - '0';
    for (size_t i = fraction_length; i < 3; ++i) ms *= 10;
    while (p < value.size() && (value[p] == ' ' || value[p] == '\t')) ++p;
    if (p != value.size()) return false;
    result = ((h * 60 + m) * 60 + s) * 1000 + ms;
    return true;
}

inline std::vector<SrtCaption> parse_srt(const std::string& input, size_t* rejected = nullptr) {
    std::string data = input;
    if (data.size() >= 3 && static_cast<unsigned char>(data[0]) == 0xef && static_cast<unsigned char>(data[1]) == 0xbb && static_cast<unsigned char>(data[2]) == 0xbf) data.erase(0, 3);
    std::string normalized;
    normalized.reserve(data.size());
    for (size_t i = 0; i < data.size(); ++i) {
        if (data[i] == '\r') { if (i + 1 < data.size() && data[i + 1] == '\n') ++i; normalized += '\n'; }
        else normalized += data[i];
    }
    std::vector<SrtCaption> out;
    size_t bad = 0, block_start = 0;
    auto parse_block = [&](const std::string& block) {
        if (block.empty()) return;
        std::vector<std::string> lines;
        size_t start = 0;
        while (start <= block.size()) {
            size_t end = block.find('\n', start);
            lines.push_back(block.substr(start, end == std::string::npos ? std::string::npos : end - start));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        while (!lines.empty() && lines.back().empty()) lines.pop_back();
        if (lines.empty()) return;
        const bool has_cue_number = !lines.empty() && !lines[0].empty() &&
                                    lines[0].find_first_not_of("0123456789") == std::string::npos;
        const size_t time_line = has_cue_number ? 1 : 0;
        if (time_line >= lines.size()) { ++bad; return; }
        size_t arrow = lines[time_line].find("-->");
        if (arrow == std::string::npos) { ++bad; return; }
        int64_t begin = 0, end = 0;
        if (!parse_srt_timestamp(lines[time_line].substr(0, arrow), begin) || !parse_srt_timestamp(lines[time_line].substr(arrow + 3), end) || end < begin) { ++bad; return; }
        std::string text;
        for (size_t i = time_line + 1; i < lines.size(); ++i) { if (i > time_line + 1) text += '\n'; text += lines[i]; }
        if (text.empty()) { ++bad; return; }
        out.push_back({begin, end, text, out.size()});
    };
    while (block_start < normalized.size()) {
        size_t block_end = normalized.find("\n\n", block_start);
        if (block_end == std::string::npos) { parse_block(normalized.substr(block_start)); break; }
        parse_block(normalized.substr(block_start, block_end - block_start));
        block_start = block_end + 2;
        while (block_start < normalized.size() && normalized[block_start] == '\n') ++block_start;
    }
    if (rejected) *rejected = bad;
    return out;
}

inline std::vector<TimedBlock> map_srt_to_scene(const std::vector<SrtCaption>& captions, int64_t object_start,
                                                 int64_t object_end, int64_t source_start, double speed) {
    std::vector<TimedBlock> out;
    if (object_end <= object_start || speed <= 0) return out;
    const double source_end = source_start + speed * (object_end - object_start);
    for (const auto& caption : captions) {
        // Preserve a valid zero-length SRT cue when its source point belongs
        // to this Object.  It can be resolved by later timeline shaping.
        if (caption.start == caption.end) {
            if (caption.start < source_start || caption.start >= source_end) continue;
            int64_t point = object_start + static_cast<int64_t>((caption.start - source_start) / speed + 0.5);
            point = std::max(point, object_start);
            point = std::min(point, object_end);
            out.push_back({point, point, caption.text});
            continue;
        }
        double left = std::max<double>(caption.start, source_start);
        double right = std::min<double>(caption.end, source_end);
        if (right <= left) continue;
        int64_t start = object_start + static_cast<int64_t>((left - source_start) / speed + 0.5);
        int64_t end = object_start + static_cast<int64_t>((right - source_start) / speed + 0.5);
        start = std::max(start, object_start); end = std::min(end, object_end);
        if (end >= start) out.push_back({start, end, caption.text});
    }
    return out;
}

// Creates candidates which begin in one source-time interval.  A candidate
// already visible at the first interval's start may be included once so an
// SRTrack Object placed mid-caption preserves the existing behavior.  Ends
// are intentionally allowed to cross this interval: the timeline integrator
// will stop them at the next candidate's start.
inline std::vector<TimedBlock> map_srt_starts_to_scene(const std::vector<SrtCaption>& captions,
                                                        int64_t scene_start, int64_t output_end,
                                                        double source_start, double source_end,
                                                        double speed, bool include_active) {
    std::vector<TimedBlock> out;
    if (output_end <= scene_start || source_end <= source_start || speed <= 0) return out;
    for (const auto& caption : captions) {
        const bool begins_here = caption.start >= source_start && caption.start < source_end;
        const bool active_here = include_active && caption.start < source_start && caption.end > source_start;
        if (!begins_here && !active_here) continue;
        const double left = active_here ? source_start : static_cast<double>(caption.start);
        int64_t start = scene_start + static_cast<int64_t>(std::llround((left - source_start) / speed));
        int64_t end = scene_start + static_cast<int64_t>(std::llround((caption.end - source_start) / speed));
        start = std::max(start, scene_start);
        end = std::min(end, output_end);
        if (end >= start) out.push_back({start, end, caption.text});
    }
    return out;
}

inline std::vector<TimedBlock> map_looped_srt_starts_to_scene(const std::vector<SrtCaption>& captions,
                                                               int64_t scene_start, int64_t output_end,
                                                               double source_start, double source_end,
                                                               int64_t source_duration, double speed,
                                                               bool include_active) {
    std::vector<TimedBlock> out;
    if (output_end <= scene_start || source_end <= source_start || source_duration <= 0 || speed <= 0) return out;
    for (const auto& caption : captions) {
        const double caption_start = std::max<int64_t>(0, caption.start);
        const double caption_end = std::min<int64_t>(source_duration, caption.end);
        if (caption_end < caption_start ||
            (caption_end == caption_start && caption_start >= source_duration)) continue;
        const int64_t first_cycle = static_cast<int64_t>(std::floor((source_start - caption_end) / source_duration));
        for (int64_t cycle = first_cycle; ; ++cycle) {
            const double begin = caption_start + cycle * static_cast<double>(source_duration);
            const double end_source = caption_end + cycle * static_cast<double>(source_duration);
            if (begin >= source_end) break;
            const bool begins_here = begin >= source_start && begin < source_end;
            const bool active_here = include_active && begin < source_start && end_source > source_start;
            if (!begins_here && !active_here) continue;
            const double left = active_here ? source_start : begin;
            int64_t start = scene_start + static_cast<int64_t>(std::llround((left - source_start) / speed));
            int64_t end = scene_start + static_cast<int64_t>(std::llround((end_source - source_start) / speed));
            start = std::max(start, scene_start);
            end = std::min(end, output_end);
            if (end >= start) out.push_back({start, end, caption.text});
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const TimedBlock& left, const TimedBlock& right) {
        return left.start < right.start;
    });
    return out;
}

// Map a looping source whose configured duration is the repeat period.
// The source starts at source_start, advances at speed, then wraps to zero
// whenever it reaches source_duration.  The current non-looping range end is
// intentionally not used: D is the loop period retained by the source Object.
inline std::vector<TimedBlock> map_looped_srt_to_scene(const std::vector<SrtCaption>& captions,
                                                        int64_t object_start, int64_t object_end,
                                                        int64_t source_start, int64_t source_duration,
                                                        double speed) {
    std::vector<TimedBlock> out;
    if (object_end <= object_start || source_duration <= 0 || speed <= 0) return out;
    const int64_t source_end = source_start + static_cast<int64_t>(std::llround(speed * (object_end - object_start)));
    for (const auto& caption : captions) {
        // Preview folds the current source time into [0, D).  Match that
        // behavior here: a caption outside the configured period never
        // appears after a wrap, and a caption crossing D ends at the wrap.
        const int64_t caption_start = std::max<int64_t>(0, caption.start);
        const int64_t caption_end = std::min<int64_t>(source_duration, caption.end);
        if (caption_end < caption_start ||
            (caption_end == caption_start && caption_start >= source_duration)) continue;
        int64_t cycle = (source_start - caption_end) / source_duration;
        if (source_start - caption_end < 0 && (source_start - caption_end) % source_duration) --cycle;
        for (;; ++cycle) {
            const int64_t left_source = caption_start + cycle * source_duration;
            const int64_t right_source = caption_end + cycle * source_duration;
            if (left_source >= source_end) break;
            const int64_t left = std::max(left_source, source_start);
            const int64_t right = std::min(right_source, source_end);
            if (caption_start == caption_end) {
                if (left_source < source_start || left_source >= source_end) continue;
            } else if (right <= left) {
                continue;
            }
            int64_t start = object_start + static_cast<int64_t>(std::llround((left - source_start) / speed));
            int64_t end = object_start + static_cast<int64_t>(std::llround((right - source_start) / speed));
            start = std::max(start, object_start);
            end = std::min(end, object_end);
            if (end >= start) out.push_back({start, end, caption.text});
        }
    }
    std::stable_sort(out.begin(), out.end(), [](const TimedBlock& left, const TimedBlock& right) {
        return left.start < right.start;
    });
    return out;
}

// Map one intersection of an SRTrack Object and the video directly above it.
// The source time is deliberately based on the video's timeline start, not
// the SRTrack Object's start, matching the Preview calculation.
inline std::vector<TimedBlock> map_video_bound_srt_segment(
    const std::vector<SrtCaption>& captions, int64_t scene_start, int64_t scene_end,
    int64_t video_start, int64_t playback_start,
    double speed, bool loop, int64_t source_duration) {
    if (scene_end <= scene_start || speed <= 0) return {};
    const int64_t source_start = playback_start +
        static_cast<int64_t>(std::llround(speed * (scene_start - video_start)));
    if (loop) {
        return map_looped_srt_to_scene(captions, scene_start, scene_end,
                                       source_start, source_duration, speed);
    }
    return map_srt_to_scene(captions, scene_start, scene_end, source_start, speed);
}

inline std::vector<TimedBlock> integrate_timeline(
    std::vector<SourceTimedCaption> captions,
    SimultaneousOrder simultaneous_order = SimultaneousOrder::upper_layer_first) {
    std::stable_sort(captions.begin(), captions.end(), [simultaneous_order](const SourceTimedCaption& a, const SourceTimedCaption& b) {
        if (a.start != b.start) return a.start < b.start;
        if (a.layer != b.layer) return simultaneous_order == SimultaneousOrder::upper_layer_first
            ? a.layer < b.layer : a.layer > b.layer;
        return a.order < b.order;
    });
    std::vector<TimedBlock> out;
    bool active = false;
    SourceTimedCaption current{};
    for (const auto& next : captions) {
        if (next.end < next.start || next.text.empty()) continue;
        if (active) {
            // A later start interrupts the active caption, while the active
            // caption's own end still creates a blank interval when earlier.
            const int64_t end = std::min(current.end, next.start);
            // Equal-start captions are intentionally retained as zero-length
            // blocks.  The short-caption pass decides how to combine them.
            if (end >= current.start) out.push_back({current.start, end, current.text});
        }
        current = next;
        active = true;
    }
    if (active && current.end >= current.start) out.push_back({current.start, current.end, current.text});
    return out;
}

inline bool is_control_number(const std::string& value, bool allow_multiplier = false) {
    if (value.empty()) return true;
    size_t index = 0;
    if (allow_multiplier && value[index] == '*') ++index;
    if (index < value.size() && (value[index] == '+' || value[index] == '-')) ++index;
    bool digit = false;
    bool decimal = false;
    for (; index < value.size(); ++index) {
        const char c = value[index];
        if (c >= '0' && c <= '9') { digit = true; continue; }
        if (c == '.' && !decimal) { decimal = true; continue; }
        return false;
    }
    return digit;
}

inline bool is_control_numbers(const std::string& value) {
    if (value.empty()) return true;
    size_t start = 0;
    while (start <= value.size()) {
        const size_t end = value.find(',', start);
        if (!is_control_number(value.substr(start, end == std::string::npos ? std::string::npos : end - start), true)) return false;
        if (end == std::string::npos) return true;
        start = end + 1;
    }
    return false;
}

inline bool is_aviutl_text_control(const std::string& token) {
    if (token == "/") return true; // Text block separator.
    if (token.empty()) return false;
    const std::string payload = token.substr(1);
    switch (token[0]) {
    case '#': return true;
    case '@': case '$': return true;
    case 's': {
        const size_t comma = payload.find(',');
        return is_control_number(payload.substr(0, comma), true);
    }
    case 'r': case 'w': case 'c': return is_control_number(payload, true);
    case 'p': return is_control_numbers(payload);
    case 'g': return token.size() >= 3 && (token[1] == 'w' || token[1] == 'h') && is_control_number(token.substr(2), true);
    case 't': return token.size() >= 3 && (token[1] == 'w' || token[1] == 'h' || token[1] == 'r') && is_control_number(token.substr(2), true);
    default: return false;
    }
}

// Converts only documented AviUtl2 text controls.  It deliberately leaves
// unknown angle-bracketed text intact so ordinary prose is not lost.
inline std::string sanitize_aviutl_text(const std::string& input, bool keep_ruby, bool keep_emoji) {
    std::string output;
    output.reserve(input.size());
    for (size_t index = 0; index < input.size();) {
        if (input.compare(index, 3, "<//") == 0) {
            const size_t end = input.find("//>", index + 3);
            if (end != std::string::npos) { index = end + 3; continue; }
        }
        if (input.compare(index, 2, "<?") == 0) {
            const size_t end = input.find("?>", index + 2);
            if (end != std::string::npos) { index = end + 2; continue; }
        }
        if (input.compare(index, 3, "</>") == 0) {
            const size_t ruby_marker = input.find("<!", index + 3);
            if (ruby_marker != std::string::npos) {
                const size_t ruby_header_end = input.find('>', ruby_marker + 2);
                if (ruby_header_end != std::string::npos) {
                    const size_t ruby_end = input.find("</>", ruby_header_end + 1);
                    if (ruby_end != std::string::npos) {
                        const std::string base = sanitize_aviutl_text(input.substr(index + 3, ruby_marker - (index + 3)), keep_ruby, keep_emoji);
                        const std::string reading = sanitize_aviutl_text(input.substr(ruby_header_end + 1, ruby_end - (ruby_header_end + 1)), keep_ruby, keep_emoji);
                        output += base;
                        if (keep_ruby && !reading.empty()) output += "（" + reading + "）";
                        index = ruby_end + 3;
                        continue;
                    }
                }
            }
            index += 3;
            continue;
        }
        if (input[index] == '<') {
            const size_t end = input.find('>', index + 1);
            if (end != std::string::npos) {
                const std::string token = input.substr(index + 1, end - (index + 1));
                if (!token.empty() && token[0] == '&') {
                    if (keep_emoji && token.size() > 1) output += "（" + token.substr(1) + "）";
                    index = end + 1;
                    continue;
                }
                if (is_aviutl_text_control(token)) {
                    index = end + 1;
                    continue;
                }
            }
        }
        output += input[index++];
    }
    return output;
}

struct TextTimingControl {
    char type = 0;
    double value = 0;
    bool multiplier = false;
    bool reset = false;
};

inline bool parse_text_timing_control(const std::string& token, TextTimingControl& control) {
    if (token.empty() || (token[0] != 'r' && token[0] != 'w' && token[0] != 'c')) return false;
    control.type = token[0];
    std::string value = token.substr(1);
    if (control.type == 'r' && value.empty()) { control.reset = true; return true; }
    if (control.type != 'r' && value.empty()) return true;
    if (control.type != 'r' && value.front() == '*') { control.multiplier = true; value.erase(0, 1); }
    char* end = nullptr;
    control.value = std::strtod(value.c_str(), &end);
    return end && *end == '\0' && std::isfinite(control.value) && control.value >= 0;
}

inline std::string preserve_text_timing_controls(const std::string& input) {
    std::string output;
    for (size_t index = 0; index < input.size();) {
        if (input[index] == '<') {
            const size_t end = input.find('>', index + 1);
            if (end != std::string::npos) {
                const std::string token = input.substr(index + 1, end - index - 1);
                TextTimingControl control{};
                if (parse_text_timing_control(token, control)) {
                    output += '\x1e';
                    output += token;
                    output += '\x1f';
                    index = end + 1;
                    continue;
                }
            }
        }
        output += input[index++];
    }
    return output;
}

inline size_t utf8_character_size(const std::string& value, size_t index) {
    const unsigned char first = static_cast<unsigned char>(value[index]);
    if (first < 0x80) return 1;
    if ((first & 0xe0) == 0xc0 && index + 1 < value.size()) return 2;
    if ((first & 0xf0) == 0xe0 && index + 2 < value.size()) return 3;
    if ((first & 0xf8) == 0xf0 && index + 3 < value.size()) return 4;
    return 1;
}

inline int visible_text_units(const std::string& value) {
    int units = 0;
    for (size_t index = 0; index < value.size();) {
        if (value[index] != '\r' && value[index] != '\n') ++units;
        index += utf8_character_size(value, index);
    }
    return units;
}

struct TimingInputToken {
    bool is_control = false;
    TextTimingControl control{};
    std::string output;
    int visible_units = 0;
    bool line_break = false;
};

// Output-only text added around a timing-controlled caption. This stays
// outside AviUtl2 control parsing, so a character ID such as "<c>" is output
// literally instead of changing the timing flow.
struct TimingTextDecoration {
    std::string prefix;
    std::string suffix;
};

inline void append_timing_input_tokens(const std::string& input, bool keep_ruby,
                                       bool keep_emoji, bool emit_output,
                                       std::vector<TimingInputToken>& tokens) {
    auto literal = [&](const std::string& text) {
        tokens.push_back({false, {}, emit_output ? text : std::string{}, 0, false});
    };
    for (size_t index = 0; index < input.size();) {
        if (input.compare(index, 3, "<//") == 0) {
            const size_t end = input.find("//>", index + 3);
            if (end != std::string::npos) { index = end + 3; continue; }
        }
        if (input.compare(index, 2, "<?") == 0) {
            const size_t end = input.find("?>", index + 2);
            if (end != std::string::npos) { index = end + 2; continue; }
        }
        if (input.compare(index, 3, "</>") == 0) {
            const size_t ruby_marker = input.find("<!", index + 3);
            if (ruby_marker != std::string::npos) {
                const size_t ruby_header_end = input.find('>', ruby_marker + 2);
                if (ruby_header_end != std::string::npos) {
                    const size_t ruby_end = input.find("</>", ruby_header_end + 1);
                    if (ruby_end != std::string::npos) {
                        append_timing_input_tokens(input.substr(index + 3, ruby_marker - (index + 3)),
                                                   keep_ruby, keep_emoji, emit_output, tokens);
                        if (keep_ruby) literal("（");
                        // AviUtl2 counts the reading, even when SRTrack is configured
                        // not to preserve it in the SRT body.
                        append_timing_input_tokens(input.substr(ruby_header_end + 1,
                                                               ruby_end - (ruby_header_end + 1)),
                                                   keep_ruby, keep_emoji,
                                                   emit_output && keep_ruby, tokens);
                        if (keep_ruby) literal("）");
                        index = ruby_end + 3;
                        continue;
                    }
                }
            }
            index += 3;
            continue;
        }
        if (input[index] == '<') {
            const size_t end = input.find('>', index + 1);
            if (end != std::string::npos) {
                const std::string token = input.substr(index + 1, end - index - 1);
                TextTimingControl control{};
                if (parse_text_timing_control(token, control)) {
                    tokens.push_back({true, control, {}, 0, false});
                    index = end + 1;
                    continue;
                }
                if (!token.empty() && token[0] == '&') {
                    // A named emoji occupies one display character even when
                    // AviUtl2 has no matching image registered for its name.
                    tokens.push_back({false, {},
                                      emit_output && keep_emoji && token.size() > 1
                                          ? "（" + token.substr(1) + "）" : std::string{},
                                      1, false});
                    index = end + 1;
                    continue;
                }
                if (is_aviutl_text_control(token)) {
                    index = end + 1;
                    continue;
                }
            }
        }
        const size_t size = utf8_character_size(input, index);
        const bool line_break = input[index] == '\r' || input[index] == '\n';
        tokens.push_back({false, {}, emit_output ? input.substr(index, size) : std::string{},
                          line_break ? 0 : 1, line_break});
        index += size;
    }
}

// Builds coarse subtitle intervals from AviUtl2's timing controls.  Character
// reveal is only used to advance time; it never creates one SRT cue per glyph.
inline std::vector<TimedBlock> build_timing_controlled_text(
    const std::string& source, int64_t object_start, int64_t object_end,
    double initial_speed, bool keep_ruby, bool keep_emoji,
    bool* text_after_object_end = nullptr,
    const TimingTextDecoration* decoration = nullptr) {
    std::vector<TimedBlock> output;
    if (object_end <= object_start) return output;
    std::vector<TimingInputToken> tokens;
    append_timing_input_tokens(source, keep_ruby, keep_emoji, true, tokens);
    double cursor = static_cast<double>(object_start);
    double speed = initial_speed;
    int visible_count = 0;
    bool active = false;
    bool wait_boundary = false;
    double active_start = cursor;
    std::string active_text;
    const std::string prefix = decoration ? decoration->prefix : std::string{};
    const std::string suffix = decoration ? decoration->suffix : std::string{};
    const int prefix_units = visible_text_units(prefix);
    const int suffix_units = visible_text_units(suffix);
    auto finish = [&] {
        if (active && !active_text.empty()) {
            active_text += suffix;
            if (speed > 0) cursor += suffix_units * 1000.0 / speed;
        }
        const int64_t start = static_cast<int64_t>(std::llround(active_start));
        const int64_t end = std::min<int64_t>(object_end, static_cast<int64_t>(std::llround(cursor)));
        if (active && !active_text.empty() && end >= start) output.push_back({start, end, active_text});
        active = false;
        active_text.clear();
        visible_count = 0;
    };
    for (size_t index = 0; index < tokens.size(); ++index) {
        const auto& token = tokens[index];
        if (token.is_control) {
            const auto& control = token.control;
            if (control.type == 'r') { speed = control.reset ? initial_speed : control.value; continue; }
            const double multiplier = control.multiplier ? visible_count : 1;
            cursor += control.value * multiplier * 1000.0;
            if (control.type == 'c') {
                finish();
                wait_boundary = false;
                visible_count = 0;
                if (index + 1 < tokens.size() && tokens[index + 1].line_break) ++index;
                continue;
            }
            // A wait becomes a boundary only if a later display character
            // starts another caption.  This avoids empty cues for trailing
            // or consecutive waits.
            if (control.type == 'w' && active) wait_boundary = true;
            continue;
        }
        const bool starts_visible_text = !token.line_break &&
                                         (token.visible_units > 0 || !token.output.empty());
        if (cursor < object_end) {
            if (wait_boundary && active && starts_visible_text) finish();
            if (starts_visible_text) wait_boundary = false;
            if (!active && !token.line_break && !token.output.empty()) {
                active = true;
                active_start = cursor;
                active_text = prefix;
                // Include both sides of the resulting caption in
                // multiplier-based waits. The suffix is appended at finish.
                visible_count = prefix_units + suffix_units;
                if (speed > 0) cursor += prefix_units * 1000.0 / speed;
            }
            if (active) active_text += token.output;
            if (!token.line_break) {
                visible_count += token.visible_units;
                if (speed > 0) cursor += token.visible_units * 1000.0 / speed;
            }
        } else if (!token.line_break && !token.output.empty() && text_after_object_end) {
            *text_after_object_end = true;
        }
    }
    if (active) {
        cursor = std::max(cursor, static_cast<double>(object_end));
        finish();
    }
    return output;
}

inline std::vector<SourceTimedCaption> clip_and_rebase_sources(
    const std::vector<SourceTimedCaption>& captions, int64_t range_start, int64_t range_end) {
    std::vector<SourceTimedCaption> out;
    if (range_end <= range_start) return out;
    for (const auto& caption : captions) {
        // A pre-existing point candidate belongs to the half-open selection
        // range when its timestamp is inside it.  Do not confuse it with a
        // positive-duration candidate that merely touches a range boundary.
        if (caption.end == caption.start) {
            if (caption.start >= range_start && caption.start < range_end) {
                auto rebased = caption;
                rebased.start -= range_start;
                rebased.end -= range_start;
                out.push_back(std::move(rebased));
            }
            continue;
        }
        const int64_t start = std::max(caption.start, range_start);
        const int64_t end = std::min(caption.end, range_end);
        // Positive-duration candidates must have positive overlap.  A source
        // ending at range_start or beginning at range_end is outside.
        if (end > start) {
            auto rebased = caption;
            rebased.start = start - range_start;
            rebased.end = end - range_start;
            out.push_back(std::move(rebased));
        }
    }
    return out;
}

inline std::vector<TimedBlock> merge_caption_blocks(const std::vector<TimedBlock>& raw,
                                                     int64_t merge_duration_ms,
                                                     const std::string& separator = {}) {
    std::vector<TimedBlock> out;
    for (size_t i = 0; i < raw.size();) {
        TimedBlock block = raw[i++];
        // The inclusive rule also joins equal-start, zero-duration candidates
        // when the configured merge duration is zero.
        const int64_t merge_boundary = block.start + merge_duration_ms;
        while (block.end - block.start <= merge_duration_ms &&
               i < raw.size() && raw[i].start <= merge_boundary) {
            block.text += separator;
            block.text += raw[i].text;
            block.end = raw[i++].end;
        }
        out.push_back(std::move(block));
    }
    return out;
}

inline std::vector<TimedBlock> extend_caption_blocks(std::vector<TimedBlock> blocks,
                                                       int64_t extension_duration_ms) {
    for (size_t i = 0; i < blocks.size(); ++i) {
        TimedBlock& current = blocks[i];
        const int64_t required_end = current.start + extension_duration_ms;
        if (current.end > required_end) continue;
        if (i + 1 == blocks.size()) {
            current.end = required_end;
            continue;
        }
        // Extension never shortens or overlaps an existing caption.
        current.end = std::max(current.end, std::min(required_end, blocks[i + 1].start));
    }
    return blocks;
}

inline std::vector<TimedBlock> fill_short_gaps(std::vector<TimedBlock> blocks,
                                               int64_t gap_completion_ms) {
    for (size_t i = 0; i + 1 < blocks.size(); ++i) {
        TimedBlock& current = blocks[i];
        const TimedBlock& next = blocks[i + 1];
        const int64_t gap = next.start - current.end;
        if (gap >= 0 && gap <= gap_completion_ms) {
            current.end = next.start;
        }
    }
    return blocks;
}

// Snaps the final timeline to fixed-width time boxes without independently
// rounding every edge.  A block crossing one box boundary is assigned to the
// side where it occupies the longer duration; a block crossing more than one
// boundary becomes one long box.  The caller applies the global offset after
// this finalization step.
inline std::vector<TimedBlock> round_timeline_to_time_boxes(
    std::vector<TimedBlock> blocks, int64_t interval_ms,
    const std::string& separator = {}) {
    if (interval_ms <= 0) return blocks;

    std::stable_sort(blocks.begin(), blocks.end(), [](const TimedBlock& a, const TimedBlock& b) {
        return a.start < b.start;
    });

    auto box_start = [interval_ms](int64_t time) {
        // The exported, pre-offset timeline is normally non-negative.  Keep
        // the helper well-defined if a caller supplies an earlier value.
        const int64_t quotient = time >= 0 ? time / interval_ms
                                            : -((-time + interval_ms - 1) / interval_ms);
        return quotient * interval_ms;
    };
    auto round_end = [interval_ms](int64_t time) {
        // Time is non-negative here.  Ties deliberately round toward the
        // later box, matching ordinary half-up rounding.
        return ((time + interval_ms / 2) / interval_ms) * interval_ms;
    };

    std::vector<TimedBlock> output;
    size_t index = 0;
    while (index < blocks.size()) {
        TimedBlock& first = blocks[index];
        const int64_t start = box_start(first.start);
        const int64_t end = start + interval_ms;
        std::string text;
        auto append_text = [&](const std::string& next) {
            if (!text.empty()) text += separator;
            text += next;
        };
        bool emitted_long_box = false;
        while (index < blocks.size() && blocks[index].start < end) {
            TimedBlock& block = blocks[index];
            if (block.end <= end) {
                append_text(block.text);
                ++index;
                continue;
            }

            if (block.end <= end + interval_ms) {
                const int64_t current_side = end - block.start;
                const int64_t next_side = block.end - end;
                if (current_side >= next_side) {
                    append_text(block.text);
                    ++index;
                } else {
                    block.start = end;
                }
                break;
            }

            int64_t long_end = round_end(block.end);
            if (long_end <= end) long_end = end;
            append_text(block.text);
            ++index;
            while (index < blocks.size() && blocks[index].start < long_end) {
                TimedBlock& next = blocks[index];
                if (next.end <= long_end) {
                    append_text(next.text);
                    ++index;
                } else {
                    next.start = long_end;
                    break;
                }
            }
            if (!text.empty() && long_end > start) {
                output.push_back({start, long_end, std::move(text)});
            }
            emitted_long_box = true;
            break;
        }

        if (!emitted_long_box && !text.empty()) {
            output.push_back({start, end, std::move(text)});
        }
    }
    return output;
}

inline bool parse_offset(const std::wstring& input, int64_t& result) {
    size_t i = 0;
    while (i < input.size() && iswspace(input[i])) ++i;
    bool negative = false;
    if (i < input.size() && (input[i] == L'+' || input[i] == L'-')) negative = input[i++] == L'-';
    int64_t whole = 0, fraction = 0;
    int digits = 0, decimal_digits = 0;
    while (i < input.size() && input[i] >= L'0' && input[i] <= L'9') {
        whole = whole * 10 + (input[i++] - L'0'); ++digits;
        if (whole > 999999) return false;
    }
    if (i < input.size() && input[i] == L'.') {
        ++i;
        while (i < input.size() && input[i] >= L'0' && input[i] <= L'9') {
            if (++decimal_digits > 3) return false;
            fraction = fraction * 10 + (input[i++] - L'0');
        }
        if (!decimal_digits) return false;
    }
    if (!digits && !decimal_digits) return false;
    while (i < input.size() && iswspace(input[i])) ++i;
    if (i != input.size()) return false;
    for (int n = decimal_digits; n < 3; ++n) fraction *= 10;
    result = (whole * 1000 + fraction) * (negative ? -1 : 1);
    return true;
}

inline std::vector<Block> merge_captions(std::vector<Caption> captions) {
    std::stable_sort(captions.begin(), captions.end(), [](const Caption& a, const Caption& b) {
        return a.layer != b.layer ? a.layer < b.layer : a.start < b.start;
    });
    std::set<int> boundaries;
    for (const auto& c : captions) { boundaries.insert(c.start); boundaries.insert(c.end); }
    std::vector<Block> result;
    if (boundaries.size() < 2) return result;
    for (auto it = boundaries.begin(), next = std::next(it); next != boundaries.end(); ++it, ++next) {
        std::string text;
        for (const auto& c : captions) if (c.start <= *it && c.end >= *next) {
            if (!text.empty()) text += '\n';
            text += c.text;
        }
        if (text.empty()) continue;
        if (!result.empty() && result.back().end == *it && result.back().text == text) result.back().end = *next;
        else result.push_back({*it, *next, text});
    }
    return result;
}

inline int64_t frame_milliseconds(int frame, int rate, int scale) {
    int64_t n = int64_t(frame) * scale * 1000;
    return (n + rate / 2) / rate;
}

inline std::vector<TimedBlock> build_timeline(std::vector<Caption> captions, int rate, int scale,
                                               int64_t merge_duration_ms,
                                               int64_t extension_duration_ms) {
    std::stable_sort(captions.begin(), captions.end(), [](const Caption& a, const Caption& b) {
        return a.start != b.start ? a.start < b.start : a.layer < b.layer;
    });
    std::vector<TimedBlock> raw;
    for (size_t i=0; i<captions.size(); ++i) {
        int end = i+1 < captions.size() ? captions[i+1].start : captions[i].end;
        raw.push_back({frame_milliseconds(captions[i].start,rate,scale),
                       frame_milliseconds(end,rate,scale),captions[i].text});
    }
    return extend_caption_blocks(merge_caption_blocks(raw, merge_duration_ms),
                                 extension_duration_ms);
}

inline std::vector<TimedBlock> shift_timeline(const std::vector<TimedBlock>& blocks,
                                               int64_t offset, size_t* omitted=nullptr,
                                               size_t* clamped=nullptr) {
    std::vector<TimedBlock> out; size_t n=0, c=0;
    for (auto block:blocks) {
        block.start+=offset; block.end+=offset;
        if(offset<0 && block.end<=0) { ++n; continue; }
        if(block.start<0) { ++c; block.start=0; }
        out.push_back(block);
    }
    if(omitted) *omitted=n;
    if(clamped) *clamped=c;
    return out;
}

inline std::string format_milliseconds(int64_t ms) {
    char s[48];
    std::snprintf(s, sizeof(s), "%02lld:%02lld:%02lld,%03lld", ms/3600000, ms/60000%60, ms/1000%60, ms%1000);
    return s;
}

inline std::string timestamp(int frame, int rate, int scale) {
    return format_milliseconds(frame_milliseconds(frame, rate, scale));
}

inline std::string render_srt(const std::vector<TimedBlock>& blocks) {
    std::string out;
    for(size_t i=0;i<blocks.size();++i) {
        out+=std::to_string(i+1)+"\r\n"+format_milliseconds(blocks[i].start)+" --> "+format_milliseconds(blocks[i].end)+"\r\n";
        for(char c:blocks[i].text) { if(c=='\n') out+="\r\n"; else if(c!='\r') out+=c; }
        out+="\r\n\r\n";
    }
    return out;
}

#include "../src/aux2/core.h"
#include <cassert>

int main() {
  int64_t offset = 0;
  assert(parse_offset(L"5.250", offset) && offset == 5250);
  assert(parse_offset(L" -0.5 ", offset) && offset == -500);
  assert(!parse_offset(L"1.2345", offset));

  size_t rejected = 0;
  auto source = parse_srt(
      "\xEF\xBB\xBF" "1\r\n00:00:01,000 --> 00:00:03,000\r\n第一行\r\n第二行\r\n\r\n"
      "2\r\n00:00:05,000 --> 00:00:06,000\r\n次\r\n", &rejected);
  assert(rejected == 0 && source.size() == 2 && source[0].text == "第一行\n第二行");
  auto zero_source = parse_srt("1\n00:00:00,000 --> 00:00:00,000\nzero\n", &rejected);
  assert(rejected == 0);
  assert(zero_source.size() == 1);
  assert(zero_source[0].start == 0);
  assert(zero_source[0].end == 0);
  assert(zero_source[0].text == "zero");
  auto fractional_source = parse_srt("00:00:01.1 --> 00:00:02,12\n分数\n", &rejected);
  assert(rejected == 0 && fractional_source.size() == 1 &&
         fractional_source[0].start == 1100 && fractional_source[0].end == 2120);
  assert(parse_srt("1\n00:00:00,000 --> 00:00:00,0000\n不正\n", &rejected).empty() && rejected == 1);
  assert(parse_srt("見出し\n00:00:00,000 --> 00:00:01,000\n不正\n", &rejected).empty() && rejected == 1);

  auto mapped = map_srt_to_scene(source, 10000, 14000, 1000, 2.0);
  assert(mapped.size() == 2 && mapped[0].start == 10000 && mapped[0].end == 11000);
  assert(mapped[1].start == 12000 && mapped[1].end == 12500);
  auto zero_mapped = map_srt_to_scene(zero_source, 10000, 14000, 0, 1.0);
  assert(zero_mapped.size() == 1 && zero_mapped[0].start == 10000 &&
         zero_mapped[0].end == 10000 && zero_mapped[0].text == "zero");
  auto zero_started = map_srt_starts_to_scene(zero_source, 10000, 14000, 0, 4000, 1.0, false);
  assert(zero_started.size() == 1 && zero_started[0].start == 10000 &&
         zero_started[0].end == 10000 && zero_started[0].text == "zero");
  auto zero_looped = map_looped_srt_to_scene(
      {{1000, 1000, "zero-loop", 0}}, 0, 3500, 0, 2000, 1.0);
  assert(zero_looped.size() == 2 && zero_looped[0].start == 1000 &&
         zero_looped[0].end == 1000 && zero_looped[1].start == 3000 &&
         zero_looped[1].end == 3000);
  auto zero_looped_started = map_looped_srt_starts_to_scene(
      {{1000, 1000, "zero-loop", 0}}, 0, 3500, 0, 3500, 2000, 1.0, false);
  assert(zero_looped_started.size() == 2 && zero_looped_started[0].start == 1000 &&
         zero_looped_started[0].end == 1000 && zero_looped_started[1].start == 3000 &&
         zero_looped_started[1].end == 3000);

  auto video_bound = map_video_bound_srt_segment({{5000, 7000, "途中", 0}}, 5000, 8000,
                                                  0, 0, 1.0, false, 0);
  assert(video_bound.size() == 1 && video_bound[0].start == 5000 && video_bound[0].end == 7000);
  // Midpoint timing emits a source caption only in the interval where it
  // begins.  A previous candidate may extend past the midpoint and is then
  // stopped by the next candidate during timeline integration.
  const std::vector<SrtCaption> midpoint_source = {
      {0, 4000, "A", 0}, {4000, 7000, "B", 1}, {5500, 6500, "C", 2}};
  auto midpoint_first = map_srt_starts_to_scene(midpoint_source, 0, 8000, 0, 5000, 1.0, true);
  auto midpoint_second = map_srt_starts_to_scene(midpoint_source, 5000, 8000, 5000, 6500, 0.5, false);
  assert(midpoint_first.size() == 2 && midpoint_first[1].start == 4000 && midpoint_first[1].end == 7000);
  assert(midpoint_second.size() == 1 && midpoint_second[0].start == 6000 && midpoint_second[0].end == 8000);
  auto midpoint_joined = integrate_timeline({
      {midpoint_first[0].start, midpoint_first[0].end, midpoint_first[0].text, 0, 0},
      {midpoint_first[1].start, midpoint_first[1].end, midpoint_first[1].text, 0, 1},
      {midpoint_second[0].start, midpoint_second[0].end, midpoint_second[0].text, 0, 2}});
  assert(midpoint_joined.size() == 3 && midpoint_joined[1].end == 6000 && midpoint_joined[2].text == "C");
  auto looped = map_looped_srt_to_scene({{1000, 2000, "A", 0}, {4000, 5000, "B", 1}},
                                        10000, 22000, 4000, 5000, 1.0);
  assert(looped.size() == 5 && looped[0].text == "B" && looped[4].end == 21000);
  // Both video-bound and fix Objects use the same loop mapper.  The only
  // difference is the timeline start supplied to the transformation.
  auto fixed_looped = map_video_bound_srt_segment(
      {{1000, 2000, "A", 0}, {4000, 5000, "B", 1}}, 10000, 22000,
      10000, 4000, 1.0, true, 5000);
  assert(fixed_looped.size() == looped.size() && fixed_looped[0].text == "B" && fixed_looped[4].end == 21000);
  // A loop folds source time into [0, D): captions beyond D do not leak into
  // the next cycle, and captions crossing D end at the cycle boundary.
  auto clipped_loop = map_looped_srt_to_scene(
      {{0, 3000, "A", 0}, {3000, 6000, "B", 1}, {6000, 9000, "C", 2}},
      0, 15000, 0, 5000, 1.0);
  assert(clipped_loop.size() == 6 && clipped_loop[0].text == "A" && clipped_loop[1].text == "B");
  assert(clipped_loop[1].end == 5000 && clipped_loop[2].start == 5000 && clipped_loop[2].text == "A");
  assert(clipped_loop[5].end == 15000 && clipped_loop[5].text == "B");

  // A caption's own end creates a gap; it is never extended merely because a
  // later caption exists.
  auto interrupted = integrate_timeline({
      {0, 5000, "A", 0, 0}, {2000, 3000, "X", 1, 0}, {5000, 8000, "B", 0, 1}});
  assert(interrupted.size() == 3);
  assert(interrupted[0].start == 0 && interrupted[0].end == 2000 && interrupted[0].text == "A");
  assert(interrupted[1].start == 2000 && interrupted[1].end == 3000 && interrupted[1].text == "X");
  assert(interrupted[2].start == 5000 && interrupted[2].end == 8000 && interrupted[2].text == "B");

  // Equal-start events are processed from Layer 1 downward and all zero-length
  // intermediate candidates remain until the short-caption pass.
  auto simultaneous = integrate_timeline({
      {0, 1000, "d", 3, 0}, {0, 1000, "b", 1, 0},
      {0, 1000, "a", 0, 0}, {0, 1000, "c", 2, 0}});
  assert(simultaneous.size() == 4);
  assert(simultaneous[0].end == 0 && simultaneous[0].text == "a");
  assert(simultaneous[1].end == 0 && simultaneous[1].text == "b");
  assert(simultaneous[2].end == 0 && simultaneous[2].text == "c");
  assert(simultaneous[3].end == 1000 && simultaneous[3].text == "d");
  auto joined = merge_caption_blocks(simultaneous, 500);
  assert(joined.size() == 1 && joined[0].start == 0 && joined[0].end == 1000 && joined[0].text == "abcd");
  auto joined_with_newlines = merge_caption_blocks(simultaneous, 500, "\n");
  assert(joined_with_newlines.size() == 1 && joined_with_newlines[0].text == "a\nb\nc\nd");
  auto joined_with_zero_minimum = merge_caption_blocks(simultaneous, 0);
  assert(joined_with_zero_minimum.size() == 1 &&
         joined_with_zero_minimum[0].start == 0 &&
         joined_with_zero_minimum[0].end == 1000 &&
         joined_with_zero_minimum[0].text == "abcd");
  auto unresolved_zero = merge_caption_blocks({{0, 0, "Z"}}, 0);
  assert(unresolved_zero.size() == 1 && unresolved_zero[0].start == 0 &&
         unresolved_zero[0].end == 0 && unresolved_zero[0].text == "Z");
  const auto zero_srt = render_srt(unresolved_zero);
  assert(zero_srt.find("00:00:00,000 --> 00:00:00,000") != std::string::npos &&
         zero_srt.find("Z") != std::string::npos);
  size_t zero_omitted = 0;
  auto shifted_zero = shift_timeline(unresolved_zero, 0, &zero_omitted);
  assert(zero_omitted == 0 && shifted_zero.size() == 1 && shifted_zero[0].text == "Z");
  auto reverse_simultaneous = integrate_timeline({
      {0, 1000, "d", 3, 0}, {0, 1000, "b", 1, 0},
      {0, 1000, "a", 0, 0}, {0, 1000, "c", 2, 0}},
      SimultaneousOrder::lower_layer_first);
  auto reverse_joined = merge_caption_blocks(reverse_simultaneous, 500);
  assert(reverse_joined.size() == 1 && reverse_joined[0].text == "dcba");

  auto ordinary_short = merge_caption_blocks({{0, 100, "A"}, {300, 1000, "B"}}, 500);
  assert(ordinary_short.size() == 1 && ordinary_short[0].start == 0 && ordinary_short[0].end == 1000 && ordinary_short[0].text == "AB");
  auto ordinary_short_with_half_space = merge_caption_blocks({{0, 100, "A"}, {300, 1000, "B"}}, 500, " ");
  assert(ordinary_short_with_half_space.size() == 1 && ordinary_short_with_half_space[0].text == "A B");
  auto ordinary_short_with_full_space = merge_caption_blocks({{0, 100, "A"}, {300, 1000, "B"}}, 500, "　");
  assert(ordinary_short_with_full_space.size() == 1 && ordinary_short_with_full_space[0].text == "A　B");
  auto independently_extended = merge_caption_blocks({{0, 100, "A"}, {500, 1000, "B"}}, 500);
  assert(independently_extended.size() == 1);
  assert(independently_extended[0].start == 0 && independently_extended[0].end == 1000 && independently_extended[0].text == "AB");
  auto separated_short = merge_caption_blocks({{0, 100, "A"}, {700, 800, "B"}}, 500);
  assert(separated_short.size() == 2);
  assert(separated_short[0].start == 0 && separated_short[0].end == 100 && separated_short[0].text == "A");
  assert(separated_short[1].start == 700 && separated_short[1].end == 800 && separated_short[1].text == "B");
  auto extended_short = extend_caption_blocks(std::move(separated_short), 500);
  assert(extended_short[0].end == 500 && extended_short[1].end == 1200);
  auto bounded_extension = extend_caption_blocks({{0, 100, "A"}, {300, 1000, "B"}}, 500);
  assert(bounded_extension[0].end == 300 && bounded_extension[0].text == "A");
  auto no_extension = extend_caption_blocks({{0, 0, "Z"}}, 0);
  assert(no_extension[0].end == 0 && no_extension[0].text == "Z");
  auto cascading_short = merge_caption_blocks({{0, 100, "A"}, {300, 350, "B"}, {450, 1000, "C"}}, 500);
  assert(cascading_short.size() == 1 && cascading_short[0].start == 0 && cascading_short[0].end == 1000 && cascading_short[0].text == "ABC");
  auto final_short = extend_caption_blocks(merge_caption_blocks({{0, 50, "A"}}, 500), 500);
  assert(final_short.size() == 1 && final_short[0].end == 500);

  // Optional gap filling applies to the final timeline, independent of the
  // source that produced either adjacent subtitle.
  auto filled_gap = fill_short_gaps({{0, 100, "A"}, {250, 800, "B"}}, 200);
  assert(filled_gap[0].end == 250 && filled_gap[0].text == "A");
  auto exact_gap = fill_short_gaps({{0, 100, "A"}, {300, 800, "B"}}, 200);
  assert(exact_gap[0].end == 300);
  auto cross_source_gap = fill_short_gaps({{0, 100, "A"}, {250, 800, "B"}}, 200);
  assert(cross_source_gap[0].end == 250);
  auto disabled_gap = fill_short_gaps({{0, 100, "A"}, {250, 800, "B"}}, 0);
  assert(disabled_gap[0].end == 100);

  // Final time-box rounding does not round edges independently.  Blocks that
  // fit a box are combined, while a short boundary crossing is placed on the
  // side where it exists longer (ties stay in the current box).
  auto boxed = round_timeline_to_time_boxes({{100, 300, "A"}, {400, 900, "B"},
                                              {1100, 1400, "C"}}, 1000);
  assert(boxed.size() == 2);
  assert(boxed[0].start == 0 && boxed[0].end == 1000 && boxed[0].text == "AB");
  assert(boxed[1].start == 1000 && boxed[1].end == 2000 && boxed[1].text == "C");
  auto boxed_with_newline = round_timeline_to_time_boxes({{100, 300, "A"}, {400, 900, "B"}}, 1000, "\n");
  assert(boxed_with_newline.size() == 1 && boxed_with_newline[0].text == "A\nB");
  auto current_side = round_timeline_to_time_boxes({{700, 1300, "A"}}, 1000);
  assert(current_side.size() == 1 && current_side[0].start == 0 && current_side[0].end == 1000);
  auto next_side = round_timeline_to_time_boxes({{700, 1800, "A"}}, 1000);
  assert(next_side.size() == 1 && next_side[0].start == 1000 && next_side[0].end == 2000);
  // A long block advances the forward cursor past all of its internal boxes.
  auto long_box = round_timeline_to_time_boxes({{1200, 9600, "A"}, {9800, 11000, "B"}}, 1000);
  assert(long_box.size() == 2);
  assert(long_box[0].start == 1000 && long_box[0].end == 10000 && long_box[0].text == "A");
  assert(long_box[1].start == 10000 && long_box[1].end == 11000 && long_box[1].text == "B");
  auto rounded_long_end = round_timeline_to_time_boxes({{1200, 9400, "A"}}, 1000);
  assert(rounded_long_end.size() == 1 && rounded_long_end[0].start == 1000 && rounded_long_end[0].end == 9000);
  // Zero preserves the pre-rounding result.  A source boundary does not
  // prevent candidates in the same time box from being combined.
  auto unboxed = round_timeline_to_time_boxes({{100, 300, "A"}}, 0);
  assert(unboxed.size() == 1 && unboxed[0].start == 100 && unboxed[0].end == 300);
  auto source_boundary = round_timeline_to_time_boxes({{100, 400, "A"}, {400, 800, "B"}}, 1000);
  assert(source_boundary.size() == 1 && source_boundary[0].start == 0 && source_boundary[0].end == 1000 && source_boundary[0].text == "AB");
  auto zero_box = round_timeline_to_time_boxes({{0, 0, "Z"}}, 1000);
  assert(zero_box.size() == 1 && zero_box[0].start == 0 && zero_box[0].end == 1000 && zero_box[0].text == "Z");
  auto preserved_boxes = round_timeline_to_time_boxes({{0, 0, "A"}, {100, 900, "B"},
                                                        {900, 1300, "C"}, {1300, 2800, "D"},
                                                        {2800, 3500, "E"}}, 1000);
  std::string preserved_text;
  for (const auto& block : preserved_boxes) preserved_text += block.text;
  assert(preserved_text == "ABCDE");
  auto long_box_with_inner = round_timeline_to_time_boxes({{1200, 4500, "L"}, {4600, 4700, "M"}}, 1000);
  assert(long_box_with_inner.size() == 1 && long_box_with_inner[0].start == 1000 &&
         long_box_with_inner[0].end == 5000 && long_box_with_inner[0].text == "LM");
  auto long_box_with_inner_separator = round_timeline_to_time_boxes({{1200, 4500, "L"}, {4600, 4700, "M"}}, 1000, " ");
  assert(long_box_with_inner_separator.size() == 1 && long_box_with_inner_separator[0].text == "L M");
  auto exact_boundary = round_timeline_to_time_boxes({{0, 1000, "A"}, {1000, 2000, "B"}}, 1000);
  assert(exact_boundary.size() == 2 && exact_boundary[0].text == "A" && exact_boundary[1].text == "B");

  auto clipped = clip_and_rebase_sources({{1000, 1000, "Z", 0, 0}, {1000, 4000, "A", 0, 1},
                                          {5000, 7000, "B", 0, 2}, {0, 1000, "outside", 0, 3}},
                                         1000, 6000);
  assert(clipped.size() == 3 && clipped[0].start == 0 && clipped[0].end == 0);
  assert(clipped[1].start == 0 && clipped[1].end == 3000);
  assert(clipped[2].start == 4000 && clipped[2].end == 5000);

  // Frame selection is applied before candidates interrupt one another:
  // overlapping A/B/C are all retained and rebased, while D only touching
  // the range start is excluded rather than converted into a point caption.
  auto selected_sources = clip_and_rebase_sources({
      {0, 5000, "A", 0, 0}, {1500, 4000, "B", 1, 1},
      {2800, 3800, "C", 2, 2}, {1000, 3000, "D", 3, 3}}, 3300, 5000);
  assert(selected_sources.size() == 3);
  assert(selected_sources[0].start == 0 && selected_sources[0].end == 1700);
  assert(selected_sources[1].start == 0 && selected_sources[1].end == 700);
  assert(selected_sources[2].start == 0 && selected_sources[2].end == 500);
  auto selected_timeline = integrate_timeline(selected_sources);
  assert(selected_timeline.size() == 3 && selected_timeline[0].end == 0 &&
         selected_timeline[1].end == 0 && selected_timeline[2].text == "C");

  size_t omitted = 0;
  auto shifted = shift_timeline({{0, 1000, "A"}}, -500, &omitted);
  assert(omitted == 0 && shifted.size() == 1 && shifted[0].start == 0 && shifted[0].end == 500);
  assert(render_srt(shifted).find("00:00:00,000 --> 00:00:00,500") != std::string::npos);

  assert(sanitize_aviutl_text("A<#ffffff><s32,Meiryo,3,2><@Meiryo,3><p20,40><gw8><tw0.8>B", true, true) == "AB");
  assert(sanitize_aviutl_text("</>漢字<!>かんじ</> <&拍手>", true, true) == "漢字（かんじ） （拍手）");
  assert(sanitize_aviutl_text("</>漢字<!>かんじ</> <&拍手>", false, false) == "漢字 ");
  assert(sanitize_aviutl_text("A<r10>B", true, true) == "AB");
  assert(sanitize_aviutl_text("A<w0.5>B", true, true) == "AB");
  assert(sanitize_aviutl_text("A<c>B", true, true) == "AB");
  assert(sanitize_aviutl_text("A<//note//>B", true, true) == "AB");
  assert(sanitize_aviutl_text("A<?return 'x'?>B", true, true) == "AB");
  assert(sanitize_aviutl_text("A<r10><w0.5><c>B<//note//><?return 'x'?>C", true, true) == "ABC");
  assert(sanitize_aviutl_text("A<not-a-control>B", true, true) == "A<not-a-control>B");

  // Timing controls advance one shared cursor but never create a cue per
  // displayed character. A wait creates a boundary only when a later
  // display character starts the next caption.
  auto timed = build_timing_controlled_text("<r10>AB<c0.5>CD", 0, 10000, 0, true, true);
  assert(timed.size() == 2 && timed[0].start == 0 && timed[0].end == 700 && timed[0].text == "AB");
  assert(timed[1].start == 700 && timed[1].end == 10000 && timed[1].text == "CD");
  auto multiplied_clear = build_timing_controlled_text("<r10>AB<c*0.2>CD", 0, 10000, 0, true, true);
  assert(multiplied_clear.size() == 2 && multiplied_clear[0].end == 600 && multiplied_clear[1].start == 600);
  auto waited = build_timing_controlled_text("<r10>A<w1>B", 0, 10000, 0, true, true);
  assert(waited.size() == 2 && waited[0].start == 0 && waited[0].end == 1100 && waited[0].text == "A" &&
         waited[1].start == 1100 && waited[1].end == 10000 && waited[1].text == "B");
  auto consecutive_waits = build_timing_controlled_text("<r10>A<w1><w1>B", 0, 10000, 0, true, true);
  assert(consecutive_waits.size() == 2 && consecutive_waits[0].end == 2100 &&
         consecutive_waits[1].start == 2100 && consecutive_waits[0].text == "A" &&
         consecutive_waits[1].text == "B");
  auto long_wait = build_timing_controlled_text("<r10>A<w10>B", 0, 20000, 0, true, true);
  assert(long_wait.size() == 2 && long_wait[0].end == 10100 && long_wait[0].text == "A" &&
         long_wait[1].start == 10100 && long_wait[1].end == 20000 && long_wait[1].text == "B");
  auto trailing_wait = build_timing_controlled_text("<r10>A<w1>", 0, 10000, 0, true, true);
  assert(trailing_wait.size() == 1 && trailing_wait[0].start == 0 && trailing_wait[0].end == 10000 &&
         trailing_wait[0].text == "A");
  auto clear_to_empty = build_timing_controlled_text("<r10>AB<c>", 0, 10000, 0, true, true);
  assert(clear_to_empty.size() == 1 && clear_to_empty[0].end == 200);
  auto ignored_newline = build_timing_controlled_text("<r10>AB<c>\r\nCD", 0, 10000, 0, true, true);
  assert(ignored_newline.size() == 2 && ignored_newline[1].start == 200 && ignored_newline[1].text == "CD");
  // Export-only decorations are applied to every clear-delimited caption and
  // contribute to the timing calculation without being parsed as controls.
  const TimingTextDecoration dialogue_quote{"みもり「", "」"};
  auto decorated = build_timing_controlled_text("<r10>A<c0.5>B", 0, 10000, 0, true, true, nullptr, &dialogue_quote);
  assert(decorated.size() == 2 && decorated[0].start == 0 && decorated[0].end == 1100 && decorated[0].text == "みもり「A」");
  assert(decorated[1].start == 1100 && decorated[1].text == "みもり「B」");
  const TimingTextDecoration literal_id{"<c>：", ""};
  auto literal_decoration = build_timing_controlled_text("<r10>A", 0, 10000, 0, true, true, nullptr, &literal_id);
  assert(literal_decoration.size() == 1 && literal_decoration[0].text == "<c>：A");
  // AviUtl2 counts ruby readings for timing, but the SRT representation may
  // retain or omit that reading independently.
  auto ruby_timed = build_timing_controlled_text("<r10>A</>漢<!>かん</>B<w*0.2>C", 0, 10000, 0, true, true);
  assert(ruby_timed.size() == 2 && ruby_timed[0].end == 1500 && ruby_timed[0].text == "A漢（かん）B" &&
         ruby_timed[1].start == 1500 && ruby_timed[1].end == 10000 && ruby_timed[1].text == "C");
  auto ruby_removed = build_timing_controlled_text("<r10>A</>漢<!>かん</>B<w*0.2>C", 0, 10000, 0, false, true);
  assert(ruby_removed.size() == 2 && ruby_removed[0].end == 1500 && ruby_removed[0].text == "A漢B" &&
         ruby_removed[1].start == 1500 && ruby_removed[1].end == 10000 && ruby_removed[1].text == "C");
  // Registered and unregistered named emoji both occupy one display character.
  auto emoji_timed = build_timing_controlled_text("<r10>A<&ハート><w*0.2>C", 0, 10000, 0, true, true);
  assert(emoji_timed.size() == 2 && emoji_timed[0].end == 600 && emoji_timed[0].text == "A（ハート）" &&
         emoji_timed[1].start == 600 && emoji_timed[1].end == 10000 && emoji_timed[1].text == "C");
  auto emoji_removed = build_timing_controlled_text("<r10>A<&無効な文字列><w*0.2>C", 0, 10000, 0, true, false);
  assert(emoji_removed.size() == 2 && emoji_removed[0].end == 600 && emoji_removed[0].text == "A" &&
         emoji_removed[1].start == 600 && emoji_removed[1].end == 10000 && emoji_removed[1].text == "C");
  bool text_after_object_end = false;
  auto truncated_timing = build_timing_controlled_text("A<w10>B", 0, 1000, 0, true, true, &text_after_object_end);
  assert(text_after_object_end && truncated_timing.size() == 1 && truncated_timing[0].text == "A");
}

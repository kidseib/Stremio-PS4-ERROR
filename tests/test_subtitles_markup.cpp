// Subtitle markup: line breaks must survive, styling must not.
#include "../src/core/subtitles.h"
#include "test.h"

#include <string>
#include <vector>

TEST(subtitle_srt_line_breaks_survive_markup) {
	std::vector<SubtitleCue> cues;
	const std::string srt =
			"1\n"
			"00:00:01,000 --> 00:00:03,000\n"
			"{\\an8}First\\NSecond\n"
			"\n"
			"2\n"
			"00:00:03,000 --> 00:00:05,000\n"
			"<i>One</i><br>Two<br/>Three\n"
			"\n";
	CHECK(parse_subtitles(srt, cues));
	CHECK_EQ(cues.size(), (size_t)2);
	if (cues.size() == 2) {
		CHECK_EQ(cues[0].text, std::string("First\nSecond"));
		CHECK_EQ(cues[1].text, std::string("One\nTwo\nThree"));
		CHECK(cues[0].start > 0.99 && cues[0].start < 1.01);
		CHECK(cues[0].end > 2.99 && cues[0].end < 3.01);
	}
}

TEST(subtitle_cue_at_returns_the_line_showing_now) {
	std::vector<SubtitleCue> cues;
	parse_subtitles("1\n00:00:01,000 --> 00:00:03,000\nHello\n\n", cues);
	CHECK(cues.size() == 1);
	CHECK(cue_at(cues, 0.5) == nullptr);
	CHECK(cue_at(cues, 2.0) != nullptr);
	CHECK(cue_at(cues, 3.0) == nullptr); // ends exactly at 3 s
}

TEST(subtitle_html_entities_still_decode) {
	std::vector<SubtitleCue> cues;
	parse_subtitles("1\n00:00:01,000 --> 00:00:02,000\nA &amp; B &lt;C&gt;\n\n", cues);
	CHECK(cues.size() == 1);
	if (cues.size() == 1) CHECK_EQ(cues[0].text, std::string("A & B <C>"));
}

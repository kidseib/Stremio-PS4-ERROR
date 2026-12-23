// Selective unification: off means nothing is queried, a profile opts in per
// source, and matching merges only confident identities while keeping every
// playback source.
#include "../src/core/unified.h"
#include "../src/providers/provider.h"
#include "test.h"

#include <algorithm>

namespace {

providers::Connection connection(const std::string &id, bool enabled, int order) {
	providers::Connection c;
	c.id = id;
	c.kind = providers::Kind::JELLYFIN;
	c.label = id;
	c.base_url = "http://" + id + ".local:8096";
	c.user_id = "user-" + id;
	c.enabled = enabled;
	c.order = order;
	return c;
}

providers::Store store_with_two() {
	providers::Store store;
	std::vector<providers::Connection> list;
	list.push_back(connection("alpha", true, 0));
	list.push_back(connection("beta", true, 1));
	store.set(std::move(list));
	return store;
}

unified::Item movie(const std::string &connection_id, const std::string &item_id, const std::string &imdb,
		const std::string &title = "Dune", int year = 2021) {
	unified::Item item;
	item.kind = unified::Kind::CONNECTION;
	item.connection_id = connection_id;
	item.connection_label = connection_id;
	item.item_id = item_id;
	item.title = title;
	item.type = "movie";
	item.imdb_id = imdb;
	item.year = year;
	item.progress = 0.4f;
	return item;
}

unified::Item episode(const std::string &connection_id, const std::string &item_id, const std::string &series_imdb,
		int season, int number) {
	unified::Item item;
	item.kind = unified::Kind::CONNECTION;
	item.connection_id = connection_id;
	item.connection_label = connection_id;
	item.item_id = item_id;
	item.title = "The Bear";
	item.type = "episode";
	item.series_imdb_id = series_imdb;
	item.season = season;
	item.episode = number;
	return item;
}

profile_controls::Settings switched_on() {
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	settings.unified_home = true;
	settings.unified_services["alpha"] = true;
	settings.unified_services["beta"] = true;
	return settings;
}

} // namespace

TEST(unified_includes_eligible_services_by_default) {
	providers::Store store = store_with_two();
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	// 1.8.5: Home and Library are Prism's, so an enabled, permitted service is
	// included without a second opt-in; there is no master switch to forget.
	CHECK(unified::selected(store, settings).size() == 2);
	profile_controls::set_service(settings, "beta", profile_controls::Access::BLOCKED);
	CHECK(unified::selected(store, settings).size() == 1);
}

TEST(unified_is_per_profile_and_respects_access) {
	providers::Store store = store_with_two();
	profile_controls::Settings settings = switched_on();
	profile_controls::set_service(settings, "beta", profile_controls::Access::BLOCKED);
	std::vector<const providers::Connection *> selected = unified::selected(store, settings);
	CHECK(selected.size() == 1);
	CHECK(selected[0]->id == "alpha");

	profile_controls::Settings other;
	other.profile_id = "p2";
	profile_controls::set_service(other, "alpha", profile_controls::Access::BLOCKED);
	profile_controls::set_service(other, "beta", profile_controls::Access::BLOCKED);
	// Another profile's policy is evaluated separately; both blocked means none.
	CHECK(unified::selected(store, other).empty());

	// The connection store's 1.7 flag is not consent, but eligibility is now the
	// access policy, so a permitted enabled service is included on its own.
	providers::Connection flagged = connection("gamma", true, 2);
	flagged.include_unified = true;
	providers::Store one;
	std::vector<providers::Connection> list{ flagged };
	one.set(std::move(list));
	profile_controls::Settings open;
	open.profile_id = "p3";
	CHECK(unified::selected(one, open).size() == 1);
}

TEST(unified_skips_disabled_connections) {
	providers::Store store;
	std::vector<providers::Connection> list;
	list.push_back(connection("alpha", true, 0));
	list.push_back(connection("beta", false, 1));
	store.set(std::move(list));
	profile_controls::Settings settings = switched_on();
	const auto selected = unified::selected(store, settings);
	CHECK(selected.size() == 1);
	CHECK(selected[0]->id == "alpha");
}

TEST(unified_signature_changes_with_selection_and_stremio) {
	providers::Store store = store_with_two();
	const auto all = unified::selected(store, switched_on());
	CHECK(all.size() == 2);
	CHECK(!unified::signature(all, false).empty());
	CHECK(unified::signature(all, false) == unified::signature(all, false));
	CHECK(unified::signature(all, false) != unified::signature(all, true));
	CHECK(unified::signature(all, false) != unified::signature({ all[0] }, false));
}

TEST(unified_merges_the_same_imdb_title_across_sources) {
	std::vector<unified::Item> items{
		movie("alpha", "m1", "tt1160419"),
		movie("beta", "m9", "tt1160419"),
	};
	const std::vector<unified::Group> groups = unified::group(items, 10);
	CHECK(groups.size() == 1);
	if (groups.size() == 1) {
		CHECK(groups[0].sources.size() == 2);
		CHECK(groups[0].sources[0].connection_id == "alpha");
		CHECK(groups[0].sources[1].connection_id == "beta");
	}
}

TEST(unified_keeps_conflicting_or_missing_identities_apart) {
	// Different IMDb ids never merge, even with the same title and year.
	std::vector<unified::Group> groups = unified::group(
			{ movie("alpha", "m1", "tt111"), movie("beta", "m2", "tt222") }, 10);
	CHECK(groups.size() == 2);
	// One identified, one not: a normalized title and the same year merge it,
	// because a server copy often has no provider ids at all.
	groups = unified::group({ movie("alpha", "m1", "tt111"), movie("beta", "m2", "") }, 10);
	CHECK(groups.size() == 1);
	// ...but the same name in a different year stays apart.
	groups = unified::group(
			{ movie("alpha", "m1", "tt111", "Dune", 2021), movie("beta", "m2", "", "Dune", 1984) }, 10);
	CHECK(groups.size() == 2);
	// An unknown year is never evidence.
	groups = unified::group(
			{ movie("alpha", "m1", "tt111", "Dune", 2021), movie("beta", "m2", "", "Dune", 0) }, 10);
	CHECK(groups.size() == 2);
	// Two unidentified entries only merge on exact title, type and year.
	groups = unified::group({ movie("alpha", "m1", "", "Dune", 2021), movie("beta", "m2", "", "dune", 2021) }, 10);
	CHECK(groups.size() == 1);
	// A different year stays separate: a remake is not the same title.
	groups = unified::group({ movie("alpha", "m1", "", "Dune", 1984), movie("beta", "m2", "", "Dune", 2021) }, 10);
	CHECK(groups.size() == 2);
	// A series and a film with the same title are not the same thing.
	unified::Item series = movie("alpha", "s1", "", "Dune", 2021);
	series.type = "series";
	groups = unified::group({ movie("beta", "m2", "", "Dune", 2021), series }, 10);
	CHECK(groups.size() == 2);
}

TEST(unified_episode_identity_needs_series_and_numbers) {
	std::vector<unified::Group> groups = unified::group(
			{ episode("alpha", "e1", "tt14452776", 2, 5), episode("beta", "e9", "tt14452776", 2, 5) }, 10);
	CHECK(groups.size() == 1);
	// Same series, different episode.
	groups = unified::group(
			{ episode("alpha", "e1", "tt14452776", 2, 5), episode("beta", "e9", "tt14452776", 2, 6) }, 10);
	CHECK(groups.size() == 2);
	// Without a series id the episode ids are server-local and never match.
	groups = unified::group(
			{ episode("alpha", "e1", "", 2, 5), episode("beta", "e9", "", 2, 5) }, 10);
	CHECK(groups.size() == 2);
}

TEST(unified_groups_keep_order_dedupe_and_limit) {
	std::vector<unified::Item> items{
		movie("alpha", "a1", "tt1", "One", 2000),
		movie("beta", "b1", "tt2", "Two", 2001),
		movie("alpha", "a1", "tt1", "One", 2000), // repeated source answer
		movie("beta", "b2", "tt1", "One", 2000),  // matches alpha's first title
	};
	const std::vector<unified::Group> groups = unified::group(items, 10);
	CHECK(groups.size() == 2);
	if (groups.size() == 2) {
		CHECK(groups[0].primary.title == "One");
		CHECK(groups[0].sources.size() == 2);
		CHECK(groups[1].primary.title == "Two");
	}
	CHECK(unified::group(items, 1).size() == 1);
	CHECK(unified::group({}, 10).empty());
}

TEST(unified_title_key_folds_case_punctuation_and_articles) {
        CHECK(unified::title_key("The Bear") == "bear");
        CHECK(unified::title_key("  DUNE: Part Two  ") == "dune part two");
        CHECK(unified::title_key("Fast & Furious") == "fast furious");
        CHECK(unified::title_key("A Quiet Place") == "quiet place");
        // A word that merely starts with an article is untouched.
        CHECK(unified::title_key("Theatre of Blood") == "theatre of blood");
        CHECK(unified::title_key("") == "");
}

TEST(unified_merges_tvdb_and_title_fallbacks) {
        unified::Item a = movie("alpha", "m1", "");
        unified::Item b = movie("beta", "m2", "");
        a.tvdb_id = "81189";
        b.tvdb_id = "81189";
        CHECK(unified::group({ a, b }, 10).size() == 1);
        // A conflicting TVDB id vetoes the title match.
        b.tvdb_id = "99999";
        CHECK(unified::group({ a, b }, 10).size() == 2);
        // The same film from two servers, one with ids and one without, joins on
        // the normalized title and year.
        unified::Item identified = movie("alpha", "m1", "tt1160419");
        identified.title = "Dune: Part Two";
        unified::Item plain = movie("beta", "m2", "");
        plain.title = "dune part two";
        CHECK(unified::group({ identified, plain }, 10).size() == 1);
        // A conflicting TMDb id is just as decisive.
        unified::Item tmdb_a = movie("alpha", "m1", "");
        unified::Item tmdb_b = movie("beta", "m2", "");
        tmdb_a.tmdb_id = "438631";
        tmdb_b.tmdb_id = "438632";
        CHECK(unified::group({ tmdb_a, tmdb_b }, 10).size() == 2);
}

TEST(unified_merges_episodes_on_tvdb_series_identity) {
        unified::Item a = episode("alpha", "e1", "", 1, 3);
        unified::Item b = episode("beta", "e9", "", 1, 3);
        a.series_tvdb_id = "121361";
        b.series_tvdb_id = "121361";
        CHECK(unified::group({ a, b }, 10).size() == 1);
        b.series_tvdb_id = "999";
        CHECK(unified::group({ a, b }, 10).size() == 2);
}

TEST(unified_idless_primary_cannot_bridge_conflicting_ids) {
        // A Stremio entry often has no provider ids. Two server copies that
        // disagree on IMDb must not be folded into one group through it.
        const std::vector<unified::Group> groups = unified::group(
                        { movie("alpha", "m1", "", "Dune", 2021), movie("beta", "m2", "tt111", "Dune", 2021),
                                        movie("gamma", "m3", "tt222", "Dune", 2021) }, 10);
        CHECK(groups.size() == 2);
        // An agreeing id still merges with the id-less entry.
        const std::vector<unified::Group> agree = unified::group(
                        { movie("alpha", "m1", "", "Dune", 2021), movie("beta", "m2", "tt111", "Dune", 2021),
                                        movie("gamma", "m3", "tt111", "Dune", 2021) }, 10);
        CHECK(agree.size() == 1);
        if (agree.size() == 1) CHECK(agree[0].sources.size() == 3);
}

TEST(unified_never_merges_two_different_shows_that_share_an_id) {
        // A real server carried another show's IMDb id on a series: the card
        // titled The Suite Life of Zack & Cody was merged with the server item
        // of The Suite Life on Deck, and the card then pinned the other show.
        // A shared id with two different show names must keep them apart.
        unified::Item zack = movie("alpha", "s1", "tt1181917", "The Suite Life of Zack & Cody", 2005);
        zack.type = "series";
        unified::Item deck = movie("alpha", "s2", "tt1181917", "The Suite Life on Deck", 2008);
        deck.type = "series";
        std::vector<unified::Group> groups = unified::group({ zack, deck }, 10);
        CHECK(groups.size() == 2);
        if (groups.size() == 2) {
                CHECK(groups[0].primary.title == "The Suite Life of Zack & Cody");
                CHECK(groups[0].primary.item_id == "s1");
                CHECK(groups[0].sources.size() == 1);
                CHECK(groups[1].primary.title == "The Suite Life on Deck");
                CHECK(groups[1].sources.size() == 1);
        }
        // A Stremio entry for Zack & Cody and a server item for Deck that carries
        // Zack & Cody's id: merging them would pin the Deck copy under the Zack
        // & Cody title, which is exactly the wrong show that played.
        unified::Item stremio = movie("", "tt0426371", "tt0426371", "The Suite Life of Zack & Cody", 2005);
        stremio.kind = unified::Kind::STREMIO;
        unified::Item wrong = movie("alpha", "deck-item", "tt0426371", "The Suite Life on Deck", 2008);
        wrong.type = "series";
        groups = unified::group({ stremio, wrong }, 10);
        CHECK(groups.size() == 2);
        if (groups.size() == 2) CHECK(groups[0].sources.size() == 1);
        // The same show from two sources with "and" against "&" still merges
        // on its id: a spelling difference is not a different show.
        unified::Item spelled = movie("alpha", "s3", "tt0426371", "The Suite Life of Zack and Cody", 2005);
        spelled.type = "series";
        unified::Item ampersand = movie("beta", "s4", "tt0426371", "The Suite Life of Zack & Cody", 2005);
        ampersand.type = "series";
        groups = unified::group({ spelled, ampersand }, 10);
        CHECK(groups.size() == 1);
        if (groups.size() == 1) CHECK(groups[0].sources.size() == 2);
        // names that are not the same title do not agree, and a missing name
        // agrees with nothing.
        CHECK(unified::titles_agree("The Suite Life of Zack and Cody", "The Suite Life of Zack & Cody"));
        CHECK(!unified::titles_agree("The Suite Life of Zack & Cody", "The Suite Life on Deck"));
        CHECK(!unified::titles_agree("", ""));
}

TEST(unified_titles_agree_ignores_a_naming_habit_but_not_a_country_note) {
        // Jellyfin and an add-on often name the same show a little differently.
        CHECK(unified::titles_agree("Marvel's Daredevil", "Daredevil"));
        CHECK(unified::titles_agree("Daredevil", "Marvel's Daredevil"));
        CHECK(unified::titles_agree("The Office (US)", "The Office"));
        CHECK(unified::titles_agree("The Office", "The Office (US)"));
        // Two versions of a show with different notes are two shows.
        CHECK(!unified::titles_agree("The Office (US)", "The Office (UK)"));
        CHECK(!unified::titles_agree("The Suite Life (2005)", "The Suite Life (2008)"));
        // Different shows stay apart whatever the brackets.
        CHECK(!unified::titles_agree("The Suite Life of Zack & Cody (2005)", "The Suite Life on Deck (2008)"));
}

// Selective unification: off means nothing is queried, a profile opts in per
// connection, and a blocked or disabled service can never join the shelf.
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

unified::Entry entry(const std::string &connection_id, const std::string &item_id) {
	unified::Entry e;
	e.connection_id = connection_id;
	e.item_id = item_id;
	e.title = "Title " + item_id;
	return e;
}

} // namespace

TEST(unified_off_makes_no_selection) {
	providers::Store store = store_with_two();
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	settings.unified_services["alpha"] = true;
	settings.unified_services["beta"] = true;
	CHECK(unified::selected(store, settings).empty()); // master switch still off
	settings.unified_home = true;
	CHECK(unified::selected(store, settings).size() == 2);
}

TEST(unified_is_per_profile_and_respects_access) {
	providers::Store store = store_with_two();
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	settings.unified_home = true;
	settings.unified_services["alpha"] = true;
	settings.unified_services["beta"] = true;
	// Blocking a service removes it even though it was opted in.
	profile_controls::set_service(settings, "beta", profile_controls::Access::BLOCKED);
	std::vector<const providers::Connection *> selected = unified::selected(store, settings);
	CHECK(selected.size() == 1);
	CHECK(selected[0]->id == "alpha");

	// Another profile has not opted in at all.
	profile_controls::Settings other;
	other.profile_id = "p2";
	other.unified_home = true;
	CHECK(unified::selected(store, other).empty());

	// The connection store's 1.7 flag is not consent.
	providers::Connection flagged = connection("gamma", true, 2);
	flagged.include_unified = true;
	providers::Store one;
	std::vector<providers::Connection> list{ flagged };
	one.set(std::move(list));
	CHECK(unified::selected(one, other).empty());
}

TEST(unified_skips_disabled_connections) {
	providers::Store store;
	std::vector<providers::Connection> list;
	list.push_back(connection("alpha", true, 0));
	list.push_back(connection("beta", false, 1));
	store.set(std::move(list));
	profile_controls::Settings settings;
	settings.profile_id = "p1";
	settings.unified_home = true;
	settings.unified_services["alpha"] = true;
	settings.unified_services["beta"] = true;
	const auto selected = unified::selected(store, settings);
	CHECK(selected.size() == 1);
	CHECK(selected[0]->id == "alpha");
}

TEST(unified_merge_interleaves_and_keeps_identity) {
	std::vector<std::vector<unified::Entry>> sources;
	sources.push_back({ entry("alpha", "1"), entry("alpha", "2"), entry("alpha", "3") });
	sources.push_back({ entry("beta", "1"), entry("beta", "2") });
	const std::vector<unified::Entry> merged = unified::merge(sources, 10);
	CHECK(merged.size() == 5);
	CHECK(merged[0].connection_id == "alpha");
	CHECK(merged[1].connection_id == "beta");
	CHECK(merged[2].connection_id == "alpha");
	// The same item id on two servers is two different items.
	CHECK(merged[0].item_id == merged[1].item_id);
	// A duplicate within one source is dropped, not doubled.
	const std::vector<unified::Entry> twice = unified::merge({ { entry("alpha", "1"), entry("alpha", "1") } }, 10);
	CHECK(twice.size() == 1);
	CHECK(unified::merge(sources, 2).size() == 2);
	CHECK(unified::merge({}, 10).empty());
	CHECK(unified::merge({ {} }, 10).empty());
}

TEST(unified_signature_changes_with_selection) {
	providers::Store store = store_with_two();
	const auto all = unified::selected(store, [] {
		profile_controls::Settings s;
		s.profile_id = "p1";
		s.unified_home = true;
		s.unified_services["alpha"] = true;
		s.unified_services["beta"] = true;
		return s;
	}());
	CHECK(all.size() == 2);
	const std::string a = unified::signature(all);
	CHECK(!a.empty());
	CHECK(a == unified::signature(all));
	CHECK(a != unified::signature({ all[0] }));
}

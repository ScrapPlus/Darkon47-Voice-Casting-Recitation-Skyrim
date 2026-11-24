// Voice Casting - Recitations: read a long passage aloud to charge a spell with a massive
// multiplier. Each recitation is a text (a poem, an oath, a whole short story) bound to one spell
// or to any, and the more of it you read before casting, the stronger the cast.
//
// Recitations are added and edited in game (Voice Casting's MCM, Add-ons): from a text file, from
// typed text, or from a book the character carries. They can be taught by items, need a perk, or
// lend their power to every cast while an item is worn or carried or a perk is held.
//
// The recitations come from Data/SKSE/Plugins/VoiceCastingRecitations.json and from any .json
// other mods drop into Data/SKSE/Plugins/VoiceCastingRecitations/ (the texts live there too).
// Neither file is ever rewritten: changes made in game are kept in the save, per character. A
// recitation added in game from typed text or a book saves its text as a new .txt beside the
// others. It uses only Voice Casting's public API (VoiceCastingAPI.h).

#include "VoiceCastingAddon.h"

namespace
{
	using namespace vcsub;

	constexpr auto kConfigPath = "Data/SKSE/Plugins/VoiceCastingRecitations.json";
	constexpr auto kTextFolder = "Data/SKSE/Plugins/VoiceCastingRecitations/";
	constexpr auto kOwner = "VoiceCastingRecitations";

	struct Recitation
	{
		std::string id;
		std::string file;
		std::string spell;  // "Plugin.esp|0x012FCD", or "" for any spell
		bool        enabled = true;
		float       quietSeconds = 60.0f;
		int         whenQuiet = 0;  // 0 keep, 1 set aside (pause), 2 forget
		std::string resumeWords;    // a command that takes a set-aside reading up again
		std::string restartWords;   // a command that throws the reading away
		float       minimum = 0.0f;
		bool        requireWhole = false;
		float       curve = 1.0f;
		// the cast when the whole text was read; less read gives that much of the way from 1
		float magnitude = 1.0f;
		float duration = 1.0f;
		float area = 1.0f;
		float range = 1.0f;
		float cost = 1.0f;
		float experience = 1.0f;
		int   count = 1;
		float       mishapBelow = 0.0f;
		float       mishapChance = 0.0f;
		std::string mishapReason = "the half-told words twist in your mouth";
		Access      access;
		float       autoShare = 1.0f;  // how much of the full effect an item or perk lends by itself
		bool        listening = false;  // registered with Voice Casting
	};

	std::vector<Recitation> g_recitations;
	std::vector<Recitation> g_shipped;         // the shipped file and dropped-in files
	bool                    g_edited = false;  // this character changed something: kept in the save
	int                     g_selected = 0;
	std::string             g_lastCast;                    // the last voice-cast spell's key
	std::vector<std::string> g_menuFiles, g_menuBooks, g_menuSpells;  // the menus' entries as last offered

	// one entry of a file; its id is "" when it lacks an id or a text file
	Recitation recitation_from(const nlohmann::json& item)
	{
		Recitation r;
		r.id = item.value("id", "");
		r.file = item.value("file", "");
		if (r.id.empty() || r.file.empty()) {
			r.id.clear();
			return r;
		}
		r.spell = item.value("spell", "");
		r.enabled = item.value("enabled", true);
		r.quietSeconds = item.value("quietSeconds", r.quietSeconds);
		const auto quiet = item.value("whenQuiet", "keep");
		r.whenQuiet = quiet == "pause" ? 1 : quiet == "forget" ? 2 : 0;
		r.resumeWords = item.value("resumeWords", "");
		r.restartWords = item.value("restartWords", "");
		r.minimum = item.value("minimum", r.minimum);
		r.requireWhole = item.value("requireWhole", r.requireWhole);
		r.curve = (std::max)(item.value("curve", r.curve), 0.05f);
		if (const auto full = item.find("atFull"); full != item.end() && full->is_object()) {
			r.magnitude = full->value("magnitude", 1.0f);
			r.duration = full->value("duration", 1.0f);
			r.area = full->value("area", 1.0f);
			r.range = full->value("range", 1.0f);
			r.cost = full->value("cost", 1.0f);
			r.experience = full->value("experience", 1.0f);
			r.count = (std::max)(full->value("count", 1), 1);
		}
		r.mishapBelow = item.value("mishapBelow", r.mishapBelow);
		r.mishapChance = item.value("mishapChance", r.mishapChance);
		r.mishapReason = item.value("mishapReason", r.mishapReason);
		r.autoShare = item.value("autoShare", r.autoShare);
		r.access.read(item);
		return r;
	}

	std::vector<Recitation> parse(const nlohmann::json& a_doc)
	{
		std::vector<Recitation> out;
		for (const auto& item : a_doc.value("recitations", nlohmann::json::array())) {
			if (auto r = recitation_from(item); !r.id.empty()) {
				out.push_back(std::move(r));
			}
		}
		return out;
	}

	// the shipped file, then every dropped-in file's recitations (an id already taken is skipped)
	std::vector<Recitation> read_shipped()
	{
		std::vector<Recitation> out;
		try {
			std::ifstream in(kConfigPath);
			if (in) {
				out = parse(nlohmann::json::parse(in, nullptr, true, true));  // comments allowed
			} else {
				logs::warn("{} is missing; only dropped-in recitations", kConfigPath);
			}
		} catch (const std::exception& e) {
			logs::error("{} is not valid JSON: {}", kConfigPath, e.what());
		}
		for (const auto& item : dropped_in(kTextFolder, "recitations")) {
			auto r = recitation_from(item);
			if (!r.id.empty() && std::ranges::none_of(out, [&](const Recitation& o) { return o.id == r.id; })) {
				out.push_back(std::move(r));
			}
		}
		return out;
	}

	json to_json(const std::vector<Recitation>& a_list)
	{
		json doc;
		doc["about"] = "Voice Casting - Recitations, as one character set it in game. atFull numbers are multipliers at the whole text read (1 = no change). Form keys are \"Plugin.esp|0x012FCD\".";
		auto& list = doc["recitations"] = json::array();
		for (const auto& r : a_list) {
			json item;
			item["id"] = r.id;
			item["file"] = r.file;
			item["spell"] = r.spell;
			item["enabled"] = r.enabled;
			item["atFull"] = { { "magnitude", r.magnitude }, { "duration", r.duration }, { "area", r.area }, { "range", r.range }, { "cost", r.cost }, { "experience", r.experience }, { "count", r.count } };
			item["curve"] = r.curve;
			item["minimum"] = r.minimum;
			item["requireWhole"] = r.requireWhole;
			item["quietSeconds"] = r.quietSeconds;
			item["whenQuiet"] = r.whenQuiet == 1 ? "pause" : r.whenQuiet == 2 ? "forget" : "keep";
			item["resumeWords"] = r.resumeWords;
			item["restartWords"] = r.restartWords;
			item["mishapBelow"] = r.mishapBelow;
			item["mishapChance"] = r.mishapChance;
			item["mishapReason"] = r.mishapReason;
			item["autoShare"] = r.autoShare;
			r.access.write(item);
			list.push_back(std::move(item));
		}
		return doc;
	}

	// a change made on the settings page: this character's own from now on, kept in the save
	void save_config()
	{
		g_edited = true;
	}

	Recitation* find(const std::string& a_id)
	{
		const auto it = std::ranges::find_if(g_recitations, [&](const Recitation& r) { return r.id == a_id; });
		return it == g_recitations.end() ? nullptr : &*it;
	}

	// (Re)registers one recitation with Voice Casting: its text, its spell, its quiet time and its
	// command words. "" when it is listened for (or switched off), else why not. Its reading
	// starts over.
	std::string listen_for(Recitation& a_r)
	{
		api->UnregisterRecitation(a_r.id.c_str());
		api->UnregisterCommand(("recite.resume." + a_r.id).c_str());
		api->UnregisterCommand(("recite.restart." + a_r.id).c_str());
		a_r.listening = false;
		if (!a_r.enabled) {
			return {};
		}
		std::ifstream in(std::string(kTextFolder) + a_r.file, std::ios::binary);
		if (!in) {
			return std::format("cannot open {}{}", kTextFolder, a_r.file);
		}
		const std::string passage((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
		RE::SpellItem*    spell = nullptr;
		if (!a_r.spell.empty()) {
			auto* form = form_of(a_r.spell);
			spell = form ? form->As<RE::SpellItem>() : nullptr;
			if (!spell) {
				return std::format("no spell {} in this load order", a_r.spell);
			}
		}
		// kForgetWhenQuiet is not used: the "recitation" hook does what whenQuiet says
		if (const std::string why = api->RegisterRecitation(a_r.id.c_str(), passage.c_str(), spell, a_r.quietSeconds, 0); !why.empty()) {
			return why;
		}
		a_r.listening = true;
		std::string trouble;
		for (const auto& [words, prefix] : { std::pair{ a_r.resumeWords, "recite.resume." }, std::pair{ a_r.restartWords, "recite.restart." } }) {
			if (!words.empty()) {
				if (const std::string refused = api->RegisterCommand((std::string(prefix) + a_r.id).c_str(), words.c_str()); !refused.empty()) {
					trouble = std::format("the words \"{}\" can't be used: {}", words, refused);
				}
			}
		}
		return trouble;
	}

	// Makes a_list the recitations in use: Voice Casting listens for these and no others. Readings
	// start over.
	void apply(const std::vector<Recitation>& a_list)
	{
		for (auto& r : g_recitations) {
			r.enabled = false;
			listen_for(r);
		}
		g_recitations = a_list;
		g_selected = std::clamp(g_selected, 0, (std::max)(static_cast<int>(g_recitations.size()) - 1, 0));
		int listening = 0;
		for (auto& r : g_recitations) {
			if (const auto why = listen_for(r); !why.empty()) {
				logs::warn("{}: {}", r.id, why);
			}
			listening += r.listening ? 1 : 0;
		}
		logs::info("{} of {} recitations listened for", listening, g_recitations.size());
	}

	// from 1 (nothing read) to a_full (all read), a_share of the way
	void lend(Context* a_context, const char* a_name, float a_full, float a_share)
	{
		scale(a_context, a_name, 1.0f + (a_full - 1.0f) * a_share);
	}

	void empower(Context* a_context, const Recitation& a_r, float a_share)
	{
		lend(a_context, Value::kMagnitude, a_r.magnitude, a_share);
		lend(a_context, Value::kDuration, a_r.duration, a_share);
		lend(a_context, Value::kArea, a_r.area, a_share);
		lend(a_context, Value::kRange, a_r.range, a_share);
		lend(a_context, Value::kCost, a_r.cost, a_share);
		lend(a_context, Value::kExperience, a_r.experience, a_share);
		if (a_r.count > 1) {
			std::int32_t count = 1;
			api->GetInt(a_context, Value::kCount, &count);
			api->SetInt(a_context, Value::kCount, count * (1 + static_cast<int>(std::lround(static_cast<float>(a_r.count - 1) * a_share))));
		}
	}

	// The cast carries "recitations" = "id=0.850,other=0.200": what was read for this spell. Each
	// one of ours turns its share into the cast's strength; ones an item or perk lends apply too.
	void pre_cast(Context* a_context, void*)
	{
		const auto  charges = text(a_context, Value::kRecitations);
		bool        keep = false;
		std::size_t start = 0;
		while (start < charges.size()) {
			auto end = charges.find(',', start);
			end = end == std::string::npos ? charges.size() : end;
			const auto item = charges.substr(start, end - start);
			start = end + 1;
			const auto  eq = item.find('=');
			const auto* r = eq == std::string::npos ? nullptr : find(item.substr(0, eq));
			if (!r || !r->enabled) {
				continue;
			}
			if (!r->access.available(r->id)) {
				keep = true;  // not this character's to use (yet): nothing happens to the reading
				continue;
			}
			const float read = std::strtof(item.c_str() + eq + 1, nullptr);
			if ((r->requireWhole && read < 0.999f) || read < r->minimum) {
				keep = true;  // not enough yet: this cast is plain and the reading goes on
				continue;
			}
			if (read < r->mishapBelow && r->mishapChance > 0.0f && static_cast<float>(std::rand()) / static_cast<float>(RAND_MAX) < r->mishapChance) {
				api->SetInt(a_context, Value::kCancel, 1);
				api->SetString(a_context, Value::kReason, r->mishapReason.c_str());
				api->ResetRecitation(r->id.c_str());
				logs::info("{}: a mishap at {:.0f}% read", r->id, read * 100.0f);
				return;
			}
			const float share = std::pow(std::clamp(read, 0.0f, 1.0f), r->curve);
			empower(a_context, *r, share);
			logs::info("{}: {:.0f}% read empowers this cast ({:.0f}% of its full effect)", r->id, read * 100.0f, share * 100.0f);
		}
		if (keep) {
			api->SetInt(a_context, Value::kKeepRecitations, 1);
		}

		// lent by an item worn or carried, or a perk: no reading needed
		RE::TESForm* requested = nullptr;
		api->GetForm(a_context, Value::kRequested, &requested);
		const auto key = form_key(requested);
		for (const auto& r : g_recitations) {
			if (r.enabled && r.access.any_automatic() && (r.spell.empty() || _stricmp(r.spell.c_str(), key.c_str()) == 0) && r.access.automatic()) {
				empower(a_context, r, std::clamp(r.autoShare, 0.0f, 1.0f));
			}
		}
	}

	void post_cast(Context* a_context, void*)
	{
		RE::TESForm* requested = nullptr;
		api->GetForm(a_context, Value::kRequested, &requested);
		if (const auto key = form_key(requested); !key.empty()) {
			g_lastCast = key;
		}
	}

	// a reading went quiet: keep it, set it aside or lose it, as its entry says
	void on_recitation(Context* a_context, void*)
	{
		std::int32_t quiet = 0;
		api->GetInt(a_context, "quiet", &quiet);
		const auto* r = quiet ? find(text(a_context, "id")) : nullptr;
		if (!r) {
			return;
		}
		if (r->whenQuiet == 1) {
			api->PauseRecitation(r->id.c_str());
			api->Show(r->resumeWords.empty() ? std::format("You set \"{}\" aside.", r->id).c_str() : std::format("You set \"{}\" aside. Say \"{}\" to take it up again.", r->id, r->resumeWords).c_str(),
				"notification", 0.0f);
		} else if (r->whenQuiet == 2) {
			api->ResetRecitation(r->id.c_str());
			api->Show(std::format("\"{}\" slips from your mind.", r->id).c_str(), "notification", 0.0f);
		}
	}

	void on_command(Context* a_context, void*)
	{
		const auto id = text(a_context, "id");
		if (id.starts_with("recite.resume.")) {
			if (const auto* r = find(id.substr(14))) {
				api->ResumeRecitation(r->id.c_str());
				api->Show(std::format("You take \"{}\" up again.", r->id).c_str(), "notification", 0.0f);
			}
		} else if (id.starts_with("recite.restart.")) {
			if (const auto* r = find(id.substr(15))) {
				api->ResetRecitation(r->id.c_str());
				api->ResumeRecitation(r->id.c_str());
				api->Show(std::format("You begin \"{}\" anew.", r->id).c_str(), "notification", 0.0f);
			}
		}
	}

	void on_gain(RE::TESBoundObject* a_object)
	{
		for (const auto& r : g_recitations) {
			if (r.enabled && r.access.teaches(a_object) && learned.insert(r.id).second) {
				logs::info("{} teaches the recitation {}", a_object->GetName(), r.id);
				api->Show(std::format("{} teaches you a recitation: {}", a_object->GetName(), r.id).c_str(), "notification", 0.0f);
			}
		}
	}

	// ---- adding ----

	// letters and digits of a name, for an id or a file name
	std::string plain(const std::string& a_text, std::size_t a_max = 32)
	{
		std::string out;
		for (const unsigned char c : a_text) {
			if (std::isalnum(c) && out.size() < a_max) {
				out += static_cast<char>(c);
			}
		}
		return out;
	}

	// a book's text without its markup: tags, [pagebreak] and the like
	std::string book_text(RE::TESObjectBOOK* a_book)
	{
		RE::BSString raw;
		a_book->GetDescription(raw, nullptr);
		const std::string text = raw.c_str() ? raw.c_str() : "";
		std::string       out;
		for (std::size_t i = 0; i < text.size(); ++i) {
			if (text[i] == '<' || text[i] == '[') {
				const auto close = text.find(text[i] == '<' ? '>' : ']', i);
				if (close != std::string::npos && close - i < 200) {
					i = close;
					out += ' ';
					continue;
				}
			}
			out += text[i];
		}
		return out;
	}

	// a new entry for a text file already in the folder; "" or why not
	std::string add_entry(const std::string& a_name, const std::string& a_file)
	{
		Recitation r;
		r.id = plain(a_name);
		std::ranges::transform(r.id, r.id.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (r.id.empty()) {
			return "it needs a name with letters in it";
		}
		while (find(r.id)) {
			r.id += "x";
		}
		r.file = a_file;
		r.magnitude = 3.0f;  // a modest start; the player sets the rest
		if (const auto why = listen_for(r); !why.empty() && !r.listening) {
			return why;
		}
		g_recitations.push_back(std::move(r));
		g_selected = static_cast<int>(g_recitations.size()) - 1;
		return {};
	}

	std::string add_text(const std::string& a_name, const std::string& a_text)
	{
		std::string file = plain(a_name) + ".txt";
		std::error_code ec;
		std::filesystem::create_directories(kTextFolder, ec);
		for (int n = 2; std::filesystem::exists(std::string(kTextFolder) + file, ec); ++n) {
			file = plain(a_name) + std::to_string(n) + ".txt";
		}
		{
			std::ofstream out(std::string(kTextFolder) + file, std::ios::binary | std::ios::trunc);
			out << a_text;
		}
		const auto why = add_entry(a_name, file);
		if (!why.empty()) {
			std::filesystem::remove(std::string(kTextFolder) + file, ec);
		}
		return why;
	}

	std::vector<std::string> unused_files()
	{
		std::vector<std::string> out;
		std::error_code          ec;
		for (const auto& item : std::filesystem::directory_iterator(kTextFolder, ec)) {
			const auto name = item.path().filename().string();
			if (item.path().extension() == ".txt" && std::ranges::none_of(g_recitations, [&](const Recitation& r) { return _stricmp(r.file.c_str(), name.c_str()) == 0; })) {
				out.push_back(name);
			}
		}
		return out;
	}

	// ---- the settings page (Voice Casting's MCM, Add-ons) ----

	constexpr auto kMultiplier = "0,100,0.25,{2}x";
	constexpr auto kShare = "0,1,0.05,{2}";

	std::string joined(const std::vector<std::string>& a_names, const char* a_first)
	{
		std::string out = a_first;
		for (auto name : a_names) {
			std::ranges::replace(name, '|', '/');
			out += "|" + name;
		}
		return out;
	}

	// ---- editing a recitation's text and name (Voice Casting 0.11.0's "textarea" rows) ----

	std::string g_newName;  // the name typed for the next new recitation

	// Voice Casting draws "textarea" rows (multi-line text, on its Magelight / Prisma UI page) from 0.11.0
	bool has_textarea()
	{
		static int known = -1;
		if (known < 0) {
			char buffer[32]{};
			api->Query("version", "", buffer, sizeof(buffer));
			int major = 0, minor = 0;
			std::sscanf(buffer, "%d.%d", &major, &minor);
			known = major > 0 || minor >= 11 ? 1 : 0;
		}
		return known == 1;
	}

	std::string read_text(const Recitation& a_r)
	{
		std::ifstream in(std::string(kTextFolder) + a_r.file, std::ios::binary);
		return in ? std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>()) : std::string{};
	}

	// the shipped (or dropped-in) files are never rewritten: an edited one is saved under a name of its own
	bool shipped_file(const std::string& a_file)
	{
		return std::ranges::any_of(g_shipped, [&](const Recitation& s) { return _stricmp(s.file.c_str(), a_file.c_str()) == 0; });
	}

	// "" or why not; the reading starts over
	std::string save_text(Recitation& a_r, const std::string& a_text)
	{
		if (plain(a_text, 1000).size() < 8) {
			return "the text needs a few words at least";
		}
		std::error_code ec;
		std::filesystem::create_directories(kTextFolder, ec);
		if (shipped_file(a_r.file)) {
			std::string file = plain(a_r.id) + "_edited.txt";
			for (int n = 2; std::filesystem::exists(std::string(kTextFolder) + file, ec); ++n) {
				file = plain(a_r.id) + "_edited" + std::to_string(n) + ".txt";
			}
			a_r.file = file;
		}
		{
			std::ofstream out(std::string(kTextFolder) + a_r.file, std::ios::binary | std::ios::trunc);
			if (!out) {
				return "the file could not be written";
			}
			out << a_text;
		}
		return listen_for(a_r);
	}

	// "" or why not
	std::string rename(Recitation& a_r, const std::string& a_name)
	{
		std::string id = plain(a_name);
		std::ranges::transform(id, id.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		if (id.empty()) {
			return "it needs a name with letters in it";
		}
		if (id == a_r.id) {
			return {};
		}
		if (find(id)) {
			return "another recitation already has that name";
		}
		api->UnregisterRecitation(a_r.id.c_str());
		api->UnregisterCommand(("recite.resume." + a_r.id).c_str());
		api->UnregisterCommand(("recite.restart." + a_r.id).c_str());
		if (learned.erase(a_r.id)) {
			learned.insert(id);
		}
		a_r.id = id;
		listen_for(a_r);
		return {};
	}

	void build_page(Context* a_page)
	{
		option(a_page, "header", "", "Your recitations (select one to edit it)");
		for (std::size_t i = 0; i < g_recitations.size() && i < 30; ++i) {
			const auto& r = g_recitations[i];
			const float read = r.listening ? api->GetRecitationProgress(r.id.c_str()) : -1.0f;
			const auto  access = r.access.state(r.id);
			std::string state = !r.enabled ? "off" : !r.listening ? "not loaded" : access == "not known" || access == "needs a perk" ? access : std::format("{:.0f}% read", (std::max)(read, 0.0f) * 100.0f);
			if (static_cast<int>(i) == g_selected) {
				state += ", editing";
			}
			option(a_page, "text", std::format("s.{}", i), r.id, state, "", "Select to edit this recitation on the right.");
		}

		option(a_page, "header", "", "Add a recitation");
		g_menuFiles = unused_files();
		option(a_page, "menu", "add.file", "From a text file...", "(choose)", joined(g_menuFiles, "(cancel)"),
			std::string("Plain text files in ") + kTextFolder + " that no recitation uses yet. Drop any .txt there: a poem, an oath, a whole story.");
		g_menuBooks.clear();
		std::vector<std::string> bookNames;
		for (const auto& item : inventory()) {
			if (item.object->Is(RE::FormType::Book) && bookNames.size() < 110) {
				g_menuBooks.push_back(std::format("{:08X}", item.object->GetFormID()));
				bookNames.push_back(name_of(item.object));
			}
		}
		option(a_page, "menu", "add.book", "From a book I carry...", "(choose)", joined(bookNames, "(cancel)"), "Makes a recitation of a book in your inventory: read its text aloud to charge a spell.");
		if (has_textarea()) {
			option(a_page, "input", "add.name", "New recitation's name", g_newName, "", "A name for the recitation you write below.");
			option(a_page, "textarea", "add.text", "Write a new one", "", "",
				"Type or paste the passage: an oath, a verse, a whole story. Save makes it a recitation (and a text file in " + std::string(kTextFolder) + ").");
		} else {
			option(a_page, "input", "add.text", "From text I type", "", "", "Type (or paste) a short passage: an oath, a verse. It is saved as a text file.");
		}

		option(a_page, "header", "", "This character");
		option(a_page, "button", "reset", "Use the mod's recitations again", g_edited ? "changed here" : "as shipped",
			"Throw away every change made here for this character and use the mod's recitations (with other mods' ones)? Text files you added stay in the folder.",
			"Changes made here are kept in your save, for this character only; the mod's files are never changed.");

		option(a_page, "column", "", "");
		if (g_selected < 0 || g_selected >= static_cast<int>(g_recitations.size())) {
			option(a_page, "header", "", "No recitation selected");
			return;
		}
		const auto& r = g_recitations[g_selected];
		option(a_page, "header", "", "Editing " + r.id);
		option(a_page, "input", "e.name", "Name", r.id, "", "What it is called here. Letters and digits.");
		option(a_page, "info", "", "Text file", r.file, "", "In " + std::string(kTextFolder) + ".");
		if (has_textarea()) {
			option(a_page, "textarea", "e.text", "The text", read_text(r), "",
				"Change the words and save: the reading starts over. A text that came with a mod is saved as a copy of its own; the original is kept.");
		}
		option(a_page, "toggle", "e.enabled", "Listened for", r.enabled ? "1" : "0", "", "Off: reading it aloud does nothing.");

		// which spell it charges: any, or one the player has to hand
		g_menuSpells = { "" };
		std::vector<std::string> spellNames;
		const auto               offer = [&](const std::string& a_key, const char* a_where) {
            if (!a_key.empty() && form_of(a_key) && std::ranges::find(g_menuSpells, a_key) == g_menuSpells.end()) {
                g_menuSpells.push_back(a_key);
                spellNames.push_back(std::string(a_where) + name_of_key(a_key));
            }
		};
		if (auto* player = RE::PlayerCharacter::GetSingleton()) {
			const auto& hands = player->GetActorRuntimeData().selectedSpells;
			offer(form_key(hands[RE::Actor::SlotTypes::kRightHand]), "Right hand: ");
			offer(form_key(hands[RE::Actor::SlotTypes::kLeftHand]), "Left hand: ");
		}
		offer(g_lastCast, "Last voice cast: ");
		option(a_page, "menu", "e.spell", "Strengthens", r.spell.empty() ? "The next spell I voice-cast" : name_of_key(r.spell), joined(spellNames, "The next spell I voice-cast"),
			"Which spell the reading goes to: the next one you voice-cast, or always one spell. The choices are the spells in your hands and the last one you voice-cast.");
		option(a_page, "button", "e.reset", "Read so far", r.listening ? std::format("{:.0f}%", (std::max)(api->GetRecitationProgress(r.id.c_str()), 0.0f) * 100.0f) : "-",
			"Throw this reading away and start from the beginning?", "Select to start the reading over.");

		option(a_page, "header", "", "The cast with all of it read (1x = unchanged)");
		slider(a_page, "e.magnitude", "Strength", r.magnitude, kMultiplier, "Each effect's magnitude. Reading part of the text gives that part of the way from 1x.");
		slider(a_page, "e.duration", "Duration", r.duration, kMultiplier, "How long effects last.");
		slider(a_page, "e.area", "Area", r.area, kMultiplier, "Area of effect, for spells that have one.");
		slider(a_page, "e.range", "Range", r.range, kMultiplier, "How far projectiles fly (experimental).");
		slider(a_page, "e.cost", "Magicka cost", r.cost, kMultiplier, "Below 1 makes the cast cheaper.");
		slider(a_page, "e.experience", "Skill experience", r.experience, kMultiplier, "Experience the cast gives in its school.");
		slider(a_page, "e.count", "Times cast", r.count, "1,10,1,{0}", "The spell is cast this many times, each paid for.");

		option(a_page, "header", "", "Reading it (shares: 0.5 = half the text)");
		slider(a_page, "e.curve", "Reward curve", r.curve, "0.25,4,0.05,{2}", "1: half read gives half the boost. 2 rewards finishing (half read gives a quarter). 0.5 rewards starting.");
		slider(a_page, "e.minimum", "Least that counts", r.minimum, kShare, "Less read than this does nothing, and the reading is kept.");
		option(a_page, "toggle", "e.whole", "Only the whole text counts", r.requireWhole ? "1" : "0", "", "On: nothing happens until every line is read.");
		slider(a_page, "e.quiet", "Pause before it lapses", r.quietSeconds, "0,600,5,{0} s", "How long you can stop reading before the next setting applies. 0: never.");
		option(a_page, "menu", "e.whenquiet", "After that pause, the reading is", r.whenQuiet == 1 ? "Set aside" : r.whenQuiet == 2 ? "Lost" : "Kept", "Kept|Set aside|Lost",
			"Kept: it waits however long you stop. Set aside: it waits until you say the resume words. Lost: you start over.");
		option(a_page, "input", "e.resume", "Words to resume", r.resumeWords, "", "Say this to take a set-aside reading up again. Pick words nobody says by accident.");
		option(a_page, "input", "e.restart", "Words to start over", r.restartWords, "", "Say this to throw the reading away and begin anew.");
		slider(a_page, "e.mishapbelow", "Risky below", r.mishapBelow, kShare, "Casting with less than this read risks a mishap: the cast fails and the reading is lost. 0: never.");
		slider(a_page, "e.mishapchance", "Chance of a mishap", r.mishapChance, kShare, "0.25 = one cast in four.");

		access_rows(a_page, r.access, r.id, "recitation");
		slider(a_page, "e.autoshare", "Share it gives by itself", r.autoShare, kShare, "How much of the full effect an item or perk above gives every cast by itself, no reading needed.");
		option(a_page, "empty", "", "");
		option(a_page, "button", "e.remove", "Delete this recitation", "", "Delete " + r.id + " for this character? Its text file is kept.");
	}

	void change_page(Context* a_page)
	{
		const auto  id = text(a_page, "option");
		const auto  value = text(a_page, "value");
		const auto  number = std::strtof(value.c_str(), nullptr);
		const auto  index = static_cast<std::size_t>(std::atoi(value.c_str()));
		const bool  on = value == "1";
		Recitation* r = g_selected >= 0 && g_selected < static_cast<int>(g_recitations.size()) ? &g_recitations[g_selected] : nullptr;
		const auto  say = [&](const std::string& a_message) { api->SetString(a_page, "message", a_message.c_str()); };
		bool        relisten = false;

		if (id.starts_with("s.")) {
			g_selected = std::atoi(id.c_str() + 2);
			return;
		}
		if (id == "reset") {
			apply(g_shipped);
			g_edited = false;
			say("This character uses the mod's recitations again.");
			return;
		}
		if (id == "add.file") {
			if (index >= 1 && index <= g_menuFiles.size()) {
				const auto file = g_menuFiles[index - 1];
				if (const auto why = add_entry(std::filesystem::path(file).stem().string(), file); !why.empty()) {
					say("That file can't be used: " + why + ".");
					return;
				}
			}
		} else if (id == "add.book") {
			if (index >= 1 && index <= g_menuBooks.size()) {
				auto* book = RE::TESForm::LookupByID<RE::TESObjectBOOK>(static_cast<RE::FormID>(std::strtoul(g_menuBooks[index - 1].c_str(), nullptr, 16)));
				const auto passage = book ? book_text(book) : std::string{};
				if (plain(passage, 1000).size() < 20) {
					say("That book has no text to read aloud.");
					return;
				}
				if (const auto why = add_text(name_of(book), passage); !why.empty()) {
					say("That book can't be used: " + why + ".");
					return;
				}
			}
		} else if (id == "add.name") {
			g_newName = value;
			return;
		} else if (id == "add.text") {
			if (plain(value).size() < 8) {
				say("Type a passage of a few words at least.");
				return;
			}
			const auto name = g_newName.empty() ? std::string("Typed") : g_newName;
			if (const auto why = add_text(name, value); !why.empty()) {
				say("That text can't be used: " + why + ".");
				return;
			}
			g_newName.clear();
			say("Added. It is selected on the right: choose the spell it strengthens and how strong it is.");
		} else if (!r) {
			return;
		} else if (id == "e.name") {
			if (const auto why = rename(*r, value); !why.empty()) {
				say("Not renamed: " + why + ".");
				return;
			}
		} else if (id == "e.text") {
			if (const auto why = save_text(*r, value); !why.empty() && !r->listening) {
				say("Not saved: " + why + ".");
				return;
			}
			say("Saved. The reading starts over.");
		} else if (id == "e.enabled") {
			r->enabled = on;
			relisten = true;
		} else if (id == "e.spell") {
			r->spell = index < g_menuSpells.size() ? g_menuSpells[index] : std::string{};
			relisten = true;
		} else if (id == "e.reset") {
			api->ResetRecitation(r->id.c_str());
			api->ResumeRecitation(r->id.c_str());
		} else if (id == "e.magnitude") {
			r->magnitude = number;
		} else if (id == "e.duration") {
			r->duration = number;
		} else if (id == "e.area") {
			r->area = number;
		} else if (id == "e.range") {
			r->range = number;
		} else if (id == "e.cost") {
			r->cost = number;
		} else if (id == "e.experience") {
			r->experience = number;
		} else if (id == "e.count") {
			r->count = (std::max)(static_cast<int>(number), 1);
		} else if (id == "e.curve") {
			r->curve = (std::max)(number, 0.05f);
		} else if (id == "e.minimum") {
			r->minimum = number;
		} else if (id == "e.whole") {
			r->requireWhole = on;
		} else if (id == "e.quiet") {
			r->quietSeconds = number;
			relisten = true;
		} else if (id == "e.whenquiet") {
			r->whenQuiet = std::clamp(static_cast<int>(index), 0, 2);
		} else if (id == "e.resume") {
			r->resumeWords = value;
			relisten = true;
		} else if (id == "e.restart") {
			r->restartWords = value;
			relisten = true;
		} else if (id == "e.mishapbelow") {
			r->mishapBelow = number;
		} else if (id == "e.mishapchance") {
			r->mishapChance = number;
		} else if (id == "e.autoshare") {
			r->autoShare = number;
		} else if (id == "e.remove") {
			r->enabled = false;
			listen_for(*r);
			learned.erase(r->id);
			g_recitations.erase(g_recitations.begin() + g_selected);
			g_selected = (std::max)(g_selected - 1, 0);
		} else if (access_change(r->access, r->id, id, value)) {
			scan_inventory();  // a teacher just chosen may already be carried
		}
		if (relisten) {
			// the reading starts over: Voice Casting takes the text, spell and quiet time together
			if (const auto why = listen_for(*r); !why.empty()) {
				say("Saved, but " + why + ".");
			}
		}
		save_config();
	}

	void menu(Context* a_page, void*)
	{
		if (text(a_page, "action") == "build") {
			build_page(a_page);
		} else {
			change_page(a_page);
		}
	}

	void on_message(SKSE::MessagingInterface::Message* a_message)
	{
		if (a_message->type == SKSE::MessagingInterface::kPostPostLoad) {
			if (find_api()) {
				api->AddMenuPage(kOwner, "Recitations", menu, nullptr);
			}
		} else if (a_message->type == SKSE::MessagingInterface::kDataLoaded && api) {
			// the game's forms are loaded: spells can be looked up, and the passages registered
			g_shipped = read_shipped();
			apply(g_shipped);
			api->AddHook(Event::kPreCast, pre_cast, nullptr, 0);
			api->AddHook(Event::kPostCast, post_cast, nullptr, 0);
			api->AddHook(Event::kRecitation, on_recitation, nullptr, 0);
			api->AddHook(Event::kCommand, on_command, nullptr, 0);
			watch_gains(on_gain);
		} else if ((a_message->type == SKSE::MessagingInterface::kPostLoadGame || a_message->type == SKSE::MessagingInterface::kNewGame) && api) {
			scan_inventory();  // teachers already carried
		}
	}
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	logs::info("Voice Casting - Recitations {} loaded", SKSE::GetPluginVersion().string());
	// this character's own settings, kept in the save
	editsToSave = [] { return g_edited ? to_json(g_recitations).dump() : std::string{}; };
	editsLoaded = [](const std::string& a_text) {
		if (!api) {
			return;
		}
		if (a_text.empty()) {
			if (g_edited) {
				apply(g_shipped);
			}
			g_edited = false;
			return;
		}
		try {
			apply(parse(nlohmann::json::parse(a_text)));
			g_edited = true;
		} catch (const std::exception& e) {
			logs::error("this save's Recitations settings are unreadable ({}); using the mod's", e.what());
			apply(g_shipped);
			g_edited = false;
		}
	};
	keep_learned('VCRC');
	SKSE::GetMessagingInterface()->RegisterListener(on_message);
	return true;
}

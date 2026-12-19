// Tests on the computer the config component on a fake card in memory. The test plays the storage
// task, hands the component the text of a file on that card and reads keys it makes up itself.
//
//   defaults    without a file, with an empty one, one too large and one that does not parse,
//               every read gets its default or no value. No file is written
//   values      values in sections, lists of values and lists of sections read as the file holds
//               them. count() gets each section's and each list's length
//   clamp       a value outside its range reads as the nearer end, with a log line
//   wrong       a switch and a section read as numbers take their defaults, with a log line
//   switches    true and false read in any case. An integer read as a switch takes its default
//   numbers     valid numbers read as written; invalid values reject the whole file
//   limits      a YAML problem rejects the whole file with a log line that names its line and
//               column
//   schema      rejects the whole file on any YAML or schema problem, leaving every setting at
//               its default. A valid file and an unset value are allowed
//   free-names  a rule's * takes any name of a section and its # any entry of a list, a key may
//               take a value or a list, a choice takes its texts alone, and name() and text()
//               copy names and texts
//   set         set() adds sections, lists and entries at a list's end. It refuses the rest
//               without a change to the tree
//   remove      remove() takes an entry with everything under it. A list closes its gap
//   save        the file save() writes holds every entry of the tree, including one no part reads
//   round-trip  a saved schema-valid file reads back as the same tree
//   save-busy   a save during the previous one is refused. The file holds the first
//   save-full   a tree whose text exceeds the file's limit is not saved
//   write       write() gives the text save() writes, refuses a buffer too small for it, and a
//               rejected file gives an empty text
//   source      source() tells a read file from a missing one and a rejected one
//
// Run: pio test -e computer, which runs in CI as well.

#include "components/config.h"
#include "logging/logger.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include <unity.h>

constexpr char PATH[] = "/config.yml";

// The fake card keeps its files in memory. Each file is a string. Each slot names the file it
// holds.
struct FakeCard : CardFiles {
    std::map<std::string, std::string> files;
    std::string slotPath[SLOTS];

    bool mount() override { return true; }
    bool remount() override { return true; }
    uint32_t failedTransfers() const override { return 0; }
    uint32_t errorCode() const override { return 0; }
    bool open(uint8_t slot, const char* path, bool writes) override {
        if (files.count(path) == 0) {
            if (!writes) {
                return false;
            }
            files[path] = "";
        }
        slotPath[slot] = path;
        return true;
    }
    void close(uint8_t) override {}
    uint32_t size(uint8_t slot) override { return uint32_t(files[slotPath[slot]].size()); }
    bool read(uint8_t slot, uint32_t at, uint8_t* to, size_t n, size_t& got) override {
        const std::string& f = files[slotPath[slot]];
        got = at >= f.size() ? 0 : std::min(n, f.size() - at);
        f.copy(reinterpret_cast<char*>(to), got, at);
        return true;
    }
    bool write(uint8_t slot, uint32_t at, const uint8_t* data, size_t n) override {
        std::string& f = files[slotPath[slot]];
        if (f.size() < at + n) {
            f.resize(at + n);
        }
        f.replace(at, n, reinterpret_cast<const char*>(data), n);
        return true;
    }
    bool cut(uint8_t slot, uint32_t bytes) override {
        files[slotPath[slot]].resize(bytes);
        return true;
    }
    bool commit(uint8_t) override { return true; }
};

// The service with the storage task played by the test: a caller that waits serves the next
// request, as the storage task would meanwhile.
struct TestService : StorageService {
    explicit TestService(FakeCard& card) : StorageService(card) {}
    ~TestService() = default;

    void pause() override { serveNext(); }

    void serveAll() {
        while (serveNext()) {
        }
    }
};

// Keeps a log file in memory. Its writes end at once.
struct LogFile : AppendFile {
    std::string content;
    AppendStatus state = AppendStatus::IDLE;

    void write(uint32_t at, const uint8_t* data, size_t n) override {
        content.resize(at);
        content.append(reinterpret_cast<const char*>(data), n);
        state = AppendStatus::SUCCEEDED;
    }

    void rewrite(const uint8_t* data, size_t n) override {
        content.clear();
        write(0, data, n);
    }

    AppendStatus status() const override { return state; }
};

// The firmware's log for the tests that read it. It lives as long as the program, since
// logWarning() keeps writing to the logger that began last.
static LogFile logA;
static LogFile logB;
static uint8_t logBuffer[16384];
static Logger logger(logA, logB, logBuffer, sizeof(logBuffer));
static size_t logRead = 0;   // how much of the log the tests have looked at

// Gets the lines the config wrote since the last call.
static std::string newLines() {
    logger.flush();
    logger.update();
    logger.update();
    const std::string fresh = logA.content.substr(logRead);
    logRead = logA.content.size();
    std::string lines;
    size_t start = 0;
    for (size_t end = fresh.find('\n'); end != std::string::npos; end = fresh.find('\n', start)) {
        const std::string line = fresh.substr(start, end - start + 1);
        if (line.find(" config ") != std::string::npos) {
            lines += line;
        }
        start = end + 1;
    }
    return lines;
}

// Gets how many lines a text holds.
static size_t lineCount(const std::string& text) {
    return size_t(std::count(text.begin(), text.end(), '\n'));
}

// Owns the key strings and the rule table supplied to a Config.
struct RuleSet {
    std::vector<std::string> keys;
    std::vector<ConfigRule> entries;

    RuleSet() = default;

    RuleSet(const RuleSet& other) : keys(other.keys), entries(other.entries) {
        for (ConfigRule& rule : entries) {
            rule.key = nullptr;
        }
    }

    RuleSet(RuleSet&& other) noexcept
        : keys(std::move(other.keys)), entries(std::move(other.entries)) {
        for (ConfigRule& rule : entries) {
            rule.key = nullptr;
        }
    }

    explicit RuleSet(const std::vector<ConfigRule>& source) {
        keys.reserve(source.size());
        entries.reserve(source.size());
        for (const ConfigRule& rule : source) {
            keys.emplace_back(rule.key);
            entries.push_back({nullptr, rule.kind, rule.minimum, rule.maximum, rule.choices});
        }
    }

    bool empty() const { return entries.empty(); }
    size_t size() const { return entries.size(); }

    const ConfigRule* data() {
        for (size_t i = 0; i < entries.size(); ++i) {
            entries[i].key = keys[i].c_str();
        }
        return entries.data();
    }
};

static ConfigRule numericRule(const char* key, double minimum = -1e12, double maximum = 1e12) {
    return {key, ConfigRuleKind::NUMBER, minimum, maximum};
}

static ConfigRule integerRule(const char* key, double minimum = -1e12, double maximum = 1e12) {
    return {key, ConfigRuleKind::INTEGER, minimum, maximum};
}

static ConfigRule switchRule(const char* key) {
    return {key, ConfigRuleKind::SWITCH, 0, 0};
}

static RuleSet rules(std::initializer_list<ConfigRule> source) {
    return RuleSet(std::vector<ConfigRule>(source));
}

static RuleSet numericRules(std::initializer_list<const char*> keys, double minimum = -1e12,
                            double maximum = 1e12) {
    std::vector<ConfigRule> source;
    source.reserve(keys.size());
    for (const char* key : keys) {
        source.push_back(numericRule(key, minimum, maximum));
    }
    return RuleSet(source);
}

static RuleSet numericRules(const std::vector<std::string>& keys, double minimum = -1e12,
                            double maximum = 1e12) {
    std::vector<ConfigRule> source;
    source.reserve(keys.size());
    for (const std::string& key : keys) {
        source.push_back(numericRule(key.c_str(), minimum, maximum));
    }
    return RuleSet(source);
}

// Holds a card, its storage service and file system, and a config on them.
struct Rig {
    FakeCard card;
    TestService storage{card};
    FileSystem files{storage};
    RuleSet testRules;
    Config config;

    explicit Rig(const char* text = nullptr, RuleSet rules = {})
        : testRules(std::move(rules)),
          config(files, PATH, testRules.empty() ? CONFIG_SCHEMA_RULES : testRules.data(),
                 testRules.empty() ? sizeof CONFIG_SCHEMA_RULES / sizeof CONFIG_SCHEMA_RULES[0]
                                   : testRules.size()) {
        if (text != nullptr) {
            card.files[PATH] = text;
        }
        TEST_ASSERT_TRUE(storage.mount());
    }

    // Saves and serves the write, and gets the file.
    std::string saved() {
        TEST_ASSERT_TRUE(config.save());
        storage.serveAll();
        TEST_ASSERT_TRUE(config.saveStatus() == FileStatus::SUCCEEDED);
        return card.files[PATH];
    }
};

void setUp() {
    newLines();
}
void tearDown() {}

static void testDefaults() {
    {
        Rig rig;
        rig.config.begin();
        TEST_ASSERT_EQUAL_DOUBLE(4, rig.config.get("servo.start_deg", 4, 0, 10));
        TEST_ASSERT_FALSE(rig.config.get("servo.end_deg", 0, 10).has_value());
        TEST_ASSERT_EQUAL_UINT16(0, rig.config.count("ir.channels"));
        rig.storage.serveAll();
        TEST_ASSERT_EQUAL_UINT32(0, rig.card.files.count(PATH));
        const std::string lines = newLines();
        TEST_ASSERT_TRUE(lines.find("I config /config.yml missing or empty") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("I config servo.start_deg missing, 4 taken") !=
                         std::string::npos);
        TEST_ASSERT_EQUAL_UINT32(2, lineCount(lines));
    }
    {
        Rig rig("");
        rig.config.begin();
        TEST_ASSERT_EQUAL_DOUBLE(4, rig.config.get("a", 4, 0, 10));
        TEST_ASSERT_TRUE(newLines().find("missing or empty") != std::string::npos);
    }
    {
        const std::string large = "a: 1\n" + std::string(Config::FILE_BYTES, '#');
        Rig rig(large.c_str());
        rig.config.begin();
        TEST_ASSERT_EQUAL_DOUBLE(4, rig.config.get("a", 4, 0, 10));
        TEST_ASSERT_TRUE(newLines().find("W config /config.yml larger than 8192 bytes") !=
                         std::string::npos);
    }
    {
        const char broken[] = "a: 1\nservo:\n  start_deg: [1, 2\n  end_deg: 3\n";
        Rig rig(broken);
        rig.config.begin();
        TEST_ASSERT_EQUAL_DOUBLE(4, rig.config.get("a", 4, 0, 10));
        TEST_ASSERT_FALSE(rig.config.get("servo.end_deg", 0, 10).has_value());
        const std::string lines = newLines();
        // libyaml names where the list that never closes ended, past its start.
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("every setting at its default") != std::string::npos);
        rig.storage.serveAll();
        TEST_ASSERT_EQUAL_STRING(broken, rig.card.files[PATH].c_str());
    }
    {
        Rig rig("- 1\n- 2\n");
        rig.config.begin();
        TEST_ASSERT_TRUE(newLines().find("the top holds no section") != std::string::npos);
    }
}

static void testSource() {
    {
        Rig rig;
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::MISSING);
        TEST_ASSERT_EQUAL_UINT16(0, rig.config.warnings());
        rig.config.begin();
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::MISSING);
        TEST_ASSERT_EQUAL_UINT16(0, rig.config.warnings());
    }
    {
        Rig rig("a: 1\nservo:\n  start_deg: [1, 2\n");
        rig.config.begin();
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::REJECTED);
    }
    {
        const std::string large = "a: 1\n" + std::string(Config::FILE_BYTES, '#');
        Rig rig(large.c_str());
        rig.config.begin();
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::REJECTED);
        TEST_ASSERT_EQUAL_UINT16(1, rig.config.warnings());
    }
    {
        Rig rig("servo:\n  start_deg: 5\n");
        rig.config.begin();
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::FILE);
        TEST_ASSERT_EQUAL_UINT16(0, rig.config.warnings());
    }
    newLines();
}

static void testValues() {
    Rig rig("# the machine's settings\n"
            "servo:\n"
            "  start_deg: 5\n"
            "  speed_deg_s: 80   # degrees per second\n"
            "solenoid:\n"
            "  pull_ms: [30, 25, 20]\n"
            "ir:\n"
            "  channels:\n"
            "    - {channel: 0, order: 3}\n"
            "    - channel: 1\n"
            "      order: 2\n"
            "top: 0.5\n",
            rules({numericRule("servo.start_deg"), numericRule("servo.speed_deg_s"),
                   numericRule("solenoid.pull_ms.0"), numericRule("solenoid.pull_ms.1"),
                   numericRule("solenoid.pull_ms.2"), numericRule("ir.channels.0.channel"),
                   numericRule("ir.channels.0.order"), numericRule("ir.channels.1.channel"),
                   numericRule("ir.channels.1.order"), numericRule("top")}));
    rig.config.begin();
    TEST_ASSERT_EQUAL_DOUBLE(5, rig.config.get("servo.start_deg", 0, 0, 60));
    TEST_ASSERT_EQUAL_DOUBLE(80, *rig.config.get("servo.speed_deg_s", 10, 200));
    TEST_ASSERT_EQUAL_DOUBLE(30, rig.config.get("solenoid.pull_ms.0", 1, 0, 50));
    TEST_ASSERT_EQUAL_DOUBLE(20, rig.config.get("solenoid.pull_ms.2", 1, 0, 50));
    TEST_ASSERT_EQUAL_DOUBLE(3, *rig.config.get("ir.channels.0.order", 0, 15));
    TEST_ASSERT_EQUAL_DOUBLE(1, *rig.config.get("ir.channels.1.channel", 0, 15));
    TEST_ASSERT_EQUAL_DOUBLE(2, *rig.config.get("ir.channels.1.order", 0, 15));
    TEST_ASSERT_EQUAL_DOUBLE(0.5, rig.config.get("top", 0, 0, 1));
    TEST_ASSERT_EQUAL_UINT16(3, rig.config.count("solenoid.pull_ms"));
    TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("ir.channels"));
    TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("servo"));
    TEST_ASSERT_EQUAL_UINT16(0, rig.config.count("servo.start_deg"));
    TEST_ASSERT_EQUAL_UINT16(0, rig.config.count("nothing"));
    TEST_ASSERT_FALSE(rig.config.get("solenoid.pull_ms.3", 0, 50).has_value());
    TEST_ASSERT_FALSE(rig.config.get("servo..start_deg", 0, 60).has_value());
    TEST_ASSERT_FALSE(rig.config.get("servo.start_deg.", 0, 60).has_value());
    TEST_ASSERT_FALSE(rig.config.get("", 0, 60).has_value());
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
}

static void testClamp() {
    Rig rig("high: 12\nlow: -3\n", numericRules({"high", "low"}));
    rig.config.begin();
    TEST_ASSERT_EQUAL_DOUBLE(10, rig.config.get("high", 5, 0, 10));
    TEST_ASSERT_EQUAL_DOUBLE(0.5, rig.config.get("low", 5, 0.5, 10));
    TEST_ASSERT_EQUAL_DOUBLE(10, *rig.config.get("high", 0, 10));
    const std::string lines = newLines();
    TEST_ASSERT_TRUE(lines.find("W config high holds 12, outside 0 to 10, 10 taken") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(lines.find("W config low holds -3, outside 0.5 to 10, 0.5 taken") !=
                     std::string::npos);
    TEST_ASSERT_EQUAL_UINT32(3, lineCount(lines));
}

static void testWrong() {
    Rig rig("flag: true\nsection:\n  a: 1\nunset: ~\nnull: null\nempty:\n",
            rules({switchRule("flag"), numericRule("section.a"), numericRule("unset"),
                   numericRule("null"), numericRule("empty")}));
    rig.config.begin();
    TEST_ASSERT_EQUAL_DOUBLE(5, rig.config.get("flag", 5, 0, 10));
    TEST_ASSERT_FALSE(rig.config.get("flag", 0, 10).has_value());
    TEST_ASSERT_EQUAL_DOUBLE(5, rig.config.get("section", 5, 0, 10));
    TEST_ASSERT_FALSE(rig.config.get("section", 0, 10).has_value());
    std::string lines = newLines();
    TEST_ASSERT_TRUE(lines.find("W config flag holds no number, 5 taken") != std::string::npos);
    TEST_ASSERT_TRUE(lines.find("W config flag holds no number, left unset") != std::string::npos);
    TEST_ASSERT_TRUE(lines.find("W config section holds no number, 5 taken") != std::string::npos);
    TEST_ASSERT_EQUAL_UINT32(4, lineCount(lines));
    // A key that holds ~, null or nothing is unset and takes its default without a line.
    for (const char* key : {"unset", "null", "empty"}) {
        TEST_ASSERT_EQUAL_DOUBLE(5, rig.config.get(key, 5, 0, 10));
        TEST_ASSERT_FALSE(rig.config.get(key, 0, 10).has_value());
    }
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
}

static void testSwitches() {
    Rig rig("on: [true, TRUE, True]\n"
            "off: [false, FALSE, False]\n"
            "unset: ~\n"
            "integer: 1\n",
            rules({switchRule("on.0"), switchRule("on.1"), switchRule("on.2"), switchRule("off.0"),
                   switchRule("off.1"), switchRule("off.2"), switchRule("unset"),
                   integerRule("integer", 0, 1)}));
    rig.config.begin();
    for (int i = 0; i < 3; ++i) {
        const std::string on = "on." + std::to_string(i);
        const std::string off = "off." + std::to_string(i);
        TEST_ASSERT_TRUE(rig.config.get(on.c_str(), false));
        TEST_ASSERT_FALSE(rig.config.get(off.c_str(), true));
    }
    TEST_ASSERT_TRUE(rig.config.get("unset", true));
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
    TEST_ASSERT_TRUE(rig.config.get("integer", true));
    TEST_ASSERT_TRUE(rig.config.get("missing", true));
    const std::string lines = newLines();
    TEST_ASSERT_TRUE(lines.find("W config integer holds no switch, true taken") !=
                     std::string::npos);
    TEST_ASSERT_TRUE(lines.find("I config missing missing, true taken") != std::string::npos);
    TEST_ASSERT_EQUAL_UINT32(2, lineCount(lines));
}

static void testNumbers() {
    Rig rig("plus: +7\nminus: -2.5\nexp: 1e3\nsmall: 2.5E-2\npoint: .5\ntrail: 5.\nzero: -0\n"
            "long: 3.14159265358979\nhex: 0x10\nunit: 12mm\nhuge: 1e999\nlone: e5\ndot: .\n"
            "expless: 1e\n",
            numericRules({"plus", "minus", "exp", "small", "point", "trail", "zero", "long", "hex",
                          "unit", "huge", "lone", "dot", "expless"}));
    rig.config.begin();
    constexpr double MIN = -1e6;
    constexpr double MAX = 1e6;
    const std::string lines = newLines();
    // The six invalid numbers write one line, which names the first of them.
    TEST_ASSERT_TRUE(lines.find("W config /config.yml:9:1: hex: not a number, default taken, the "
                                "first of 6") != std::string::npos);
    TEST_ASSERT_EQUAL_UINT32(1, lineCount(lines));
    TEST_ASSERT_EQUAL_DOUBLE(7, rig.config.get("plus", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_DOUBLE(-2.5, rig.config.get("minus", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_DOUBLE(1000, rig.config.get("exp", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_DOUBLE(0.025, rig.config.get("small", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_DOUBLE(0.5, rig.config.get("point", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_DOUBLE(5, rig.config.get("trail", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_DOUBLE(0, rig.config.get("zero", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_DOUBLE(3.14159265358979, rig.config.get("long", 9, MIN, MAX));
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
    for (const char* key : {"hex", "unit", "huge", "lone", "dot", "expless"}) {
        TEST_ASSERT_EQUAL_DOUBLE(9, rig.config.get(key, 9, MIN, MAX));
    }
    TEST_ASSERT_TRUE(newLines().find("hex missing, 9 taken") != std::string::npos);
}

static void testLimits() {
    {
        Rig rig("name_longer_than_twenty_three_characters: 1\n"
                "short: a value longer than twenty-three characters\n"
                "\"a.b\": 2\n"
                "anchor: &x 3\n"
                "alias: *x\n"
                "l1: {l2: {l3: {l4: {l5: {l6: {l7: {l8: {l9: {l10: {l11: {l12: {l13: {l14: "
                "{l15: {l16: {l17: {l18: {l19: {l20: {l21: {l22: {l23: {l24: 1}, fine: "
                "2}}}}}}}}}}}}}}}}}}}}}}\n"
                "kept: 5\n",
                rules({numericRule("name_longer_than_twenty_three_characters"),
                       {"short", ConfigRuleKind::TEXT, 0, 0},
                       numericRule("anchor"),
                       numericRule("alias"),
                       numericRule("kept")}));
        rig.config.begin();
        const std::string lines = newLines();
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:3:1: the name a.b holds a dot or a 0 "
                                    "byte, left out") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:5:1: alias refers to an anchor, left "
                                    "out") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find(":6:") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("l23 lies deeper than 23 levels, left out") !=
                         std::string::npos);
        // The section l1 is no key of the rules.
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:6:1: l1: unknown key, skipped") !=
                         std::string::npos);
        TEST_ASSERT_EQUAL_UINT32(4, lineCount(lines));
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::FILE);
        // The entries the parser left out read as missing, and the rest of the file applies.
        TEST_ASSERT_EQUAL_DOUBLE(
            1, rig.config.get("name_longer_than_twenty_three_characters", 4, 0, 10));
        TEST_ASSERT_EQUAL_DOUBLE(3, rig.config.get("anchor", 4, 0, 10));
        TEST_ASSERT_EQUAL_DOUBLE(5, rig.config.get("kept", 4, 0, 10));
        char text[64];
        TEST_ASSERT_TRUE(rig.config.text("short", text, sizeof text));
        TEST_ASSERT_EQUAL_STRING("a value longer than twenty-three characters", text);
        TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
        TEST_ASSERT_EQUAL_DOUBLE(4, rig.config.get("alias", 4, 0, 10));
        TEST_ASSERT_TRUE(newLines().find("alias missing, 4 taken") != std::string::npos);
    }
    {
        // The file holds a section with more values than the tree has entries.
        std::string many = "s:\n";
        for (uint32_t i = 0; i < Config::ENTRIES + 10; ++i) {
            many += "  k" + std::to_string(i) + ": " + std::to_string(i) + "\n";
        }
        Rig rig(many.c_str());
        rig.config.begin();
        const std::string lines = newLines();
        // The tree keeps the entries it has room for, below its top and the section.
        const std::string full = "/config.yml:" + std::to_string(Config::ENTRIES + 1) +
                                 ":3: more than " + std::to_string(Config::ENTRIES) +
                                 " entries, the rest left out";
        TEST_ASSERT_TRUE(lines.find(full) != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("/config.yml:1:1: s: unknown key, skipped") !=
                         std::string::npos);
        TEST_ASSERT_EQUAL_UINT32(2, lineCount(lines));
        TEST_ASSERT_EQUAL_UINT16(Config::ENTRIES - 1, rig.config.count("s"));
    }
}

static void testSchema() {
    {
        Rig rig("lighting:\n  adapter_a: 3\n"
                "audio:\n  music_volume: null\n"
                "host:\n  boot_film: true\n");
        rig.config.begin();
        TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
    }
    {
        Rig rig("unknown_section: true\n"
                "lighting:\n"
                "  adapter_a: 7\n"
                "  unknown_key: true\n"
                "audio:\n"
                "  music_volume: text\n"
                "servo:\n"
                "  start_deg: 1.5\n"
                "  end_deg: 50\n"
                "host:\n"
                "  boot_film: maybe\n"
                "touch:\n"
                "  left_edge: 12\n"
                "  right_edge:\n"
                "    nested: 1\n");
        rig.config.begin();
        const std::string lines = newLines();
        // One line for each mistake, the two unknown keys together.
        TEST_ASSERT_EQUAL_UINT32(6, lineCount(lines));
        TEST_ASSERT_EQUAL_UINT16(6, rig.config.warnings());
        TEST_ASSERT_TRUE(lines.find("/config.yml:1:1: unknown_section: unknown key, skipped, the "
                                    "first of 2") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("/config.yml:3:3: lighting.adapter_a: outside 3 to 6, default "
                                    "taken") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("/config.yml:6:3: audio.music_volume: not a number, default "
                                    "taken") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("/config.yml:8:3: servo.start_deg: not a whole number, "
                                    "default taken") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("/config.yml:11:3: host.boot_film: not a switch, default "
                                    "taken") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("/config.yml:14:3: touch.right_edge: expected a value, default "
                                    "taken") != std::string::npos);
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::FILE);
        // The valid values beside the refused ones apply.
        TEST_ASSERT_EQUAL_DOUBLE(50, rig.config.get("servo.end_deg", 40, 0, 60));
        TEST_ASSERT_EQUAL_DOUBLE(12, rig.config.get("touch.left_edge", 327, 0, 4095));
        TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
        // Each refused value takes its default.
        TEST_ASSERT_EQUAL_DOUBLE(3, rig.config.get("lighting.adapter_a", 3, 3, 6));
        TEST_ASSERT_EQUAL_DOUBLE(4, rig.config.get("servo.start_deg", 4, 0, 60));
        TEST_ASSERT_TRUE(rig.config.get("host.boot_film", true));
        TEST_ASSERT_EQUAL_DOUBLE(4000, rig.config.get("touch.right_edge", 4000, 0, 4095));
        TEST_ASSERT_EQUAL_UINT32(4, lineCount(newLines()));
        // A save keeps the unknown keys and drops the refused values.
        const std::string saved = rig.saved();
        TEST_ASSERT_TRUE(saved.find("unknown_section: true\n") != std::string::npos);
        TEST_ASSERT_TRUE(saved.find("  unknown_key: true\n") != std::string::npos);
        TEST_ASSERT_TRUE(saved.find("music_volume") == std::string::npos);
        TEST_ASSERT_TRUE(saved.find("right_edge") == std::string::npos);
    }
    {
        Rig rig("lighting:\n  adapter_a: 4\n  adapter_a: 5\nservo:\n  end_deg: 50\n");
        rig.config.begin();
        const std::string lines = newLines();
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:3:3: adapter_a stands twice, the second "
                                    "left out") != std::string::npos);
        TEST_ASSERT_TRUE(
            lines.find("W config /config.yml rejected, every setting at its default") !=
            std::string::npos);
        TEST_ASSERT_EQUAL_UINT32(2, lineCount(lines));
        TEST_ASSERT_EQUAL_UINT16(2, rig.config.warnings());
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::REJECTED);
        TEST_ASSERT_EQUAL_DOUBLE(3, rig.config.get("lighting.adapter_a", 3, 3, 6));
        TEST_ASSERT_EQUAL_DOUBLE(40, rig.config.get("servo.end_deg", 40, 0, 60));
        TEST_ASSERT_EQUAL_UINT16(0, rig.config.count("lighting"));
    }
}

// lenient: a file a newer firmware wrote, with an unknown section at the top, an unknown key deep
// down and refused values beside valid ones in a section and in a list, then a broken file.
static void testLenient() {
    const auto known = [] {
        return rules({integerRule("lighting.adapter_a", 3, 6), numericRule("deep.a.b.c"),
                      integerRule("deep.a.list.#", 0, 9), switchRule("deep.flag")});
    };
    {
        Rig rig("ir:\n"
                "  channels:\n"
                "    - {channel: 0, order: 3}\n"
                "  gain: 4\n"
                "lighting:\n"
                "  adapter_a: 4\n"
                "deep:\n"
                "  a:\n"
                "    b:\n"
                "      c: 1.5\n"
                "      d: 2\n"
                "    list: [1, 12, 3, x]\n"
                "  flag: true\n",
                known());
        rig.config.begin();
        const std::string lines = newLines();
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:1:1: ir: unknown key, skipped, the "
                                    "first of 2") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:12:15: deep.a.list.1: outside 0 to 9, "
                                    "default taken") != std::string::npos);
        TEST_ASSERT_TRUE(lines.find("W config /config.yml:12:22: deep.a.list.3: not a number, "
                                    "default taken") != std::string::npos);
        TEST_ASSERT_EQUAL_UINT32(3, lineCount(lines));
        TEST_ASSERT_EQUAL_UINT16(3, rig.config.warnings());
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::FILE);
        TEST_ASSERT_EQUAL_DOUBLE(4, rig.config.get("lighting.adapter_a", 3, 3, 6));
        TEST_ASSERT_EQUAL_DOUBLE(1.5, rig.config.get("deep.a.b.c", 0, 0, 9));
        TEST_ASSERT_TRUE(rig.config.get("deep.flag", false));
        // The refused entries of the list stay unset, so the entries after them keep their numbers.
        TEST_ASSERT_EQUAL_UINT16(4, rig.config.count("deep.a.list"));
        TEST_ASSERT_EQUAL_DOUBLE(1, rig.config.get("deep.a.list.0", 7, 0, 9));
        TEST_ASSERT_EQUAL_DOUBLE(7, rig.config.get("deep.a.list.1", 7, 0, 9));
        TEST_ASSERT_EQUAL_DOUBLE(3, rig.config.get("deep.a.list.2", 7, 0, 9));
        TEST_ASSERT_FALSE(rig.config.get("deep.a.list.3", 0, 9).has_value());
        TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
        // The unknown deep key stays in the tree, and the second unknown key was the deep one.
        TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("deep.a.b"));
        TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("ir"));
    }
    {
        Rig rig("ir:\n  gain: 4\nlighting:\n  adapter_a: 4\n  adapter_b: [\n", known());
        rig.config.begin();
        const std::string lines = newLines();
        TEST_ASSERT_TRUE(lines.find("every setting at its default") != std::string::npos);
        TEST_ASSERT_EQUAL_UINT32(2, lineCount(lines));
        TEST_ASSERT_EQUAL_UINT16(2, rig.config.warnings());
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::REJECTED);
        TEST_ASSERT_EQUAL_DOUBLE(3, rig.config.get("lighting.adapter_a", 3, 3, 6));
    }
}

static void testSet() {
    Rig rig("kept: 1\n", numericRules({"kept", "a.b", "list.0", "list.1", "rows.0.x", "rows.0.y",
                                       "rows.1.x", "fine", "tiny", "big"}));
    rig.config.begin();
    TEST_ASSERT_TRUE(rig.config.set("a.b", 1));
    TEST_ASSERT_TRUE(rig.config.set("a.b", 2));
    TEST_ASSERT_TRUE(rig.config.set("list.0", 5));
    TEST_ASSERT_TRUE(rig.config.set("list.1", 6));
    TEST_ASSERT_TRUE(rig.config.set("rows.0.x", 1));
    TEST_ASSERT_TRUE(rig.config.set("rows.0.y", 2));
    TEST_ASSERT_TRUE(rig.config.set("rows.1.x", 3));
    TEST_ASSERT_TRUE(rig.config.set("fine", 0.1234567));
    TEST_ASSERT_TRUE(rig.config.set("tiny", -0.0000001));
    TEST_ASSERT_TRUE(rig.config.set("big", -999999999999.5));
    TEST_ASSERT_EQUAL_DOUBLE(2, *rig.config.get("a.b", 0, 10));
    TEST_ASSERT_EQUAL_DOUBLE(6, *rig.config.get("list.1", 0, 10));
    TEST_ASSERT_EQUAL_DOUBLE(3, *rig.config.get("rows.1.x", 0, 10));
    TEST_ASSERT_EQUAL_DOUBLE(0.123457, *rig.config.get("fine", 0, 10));
    TEST_ASSERT_EQUAL_DOUBLE(0, *rig.config.get("tiny", -1, 1));
    TEST_ASSERT_EQUAL_DOUBLE(-999999999999.5, *rig.config.get("big", -1e12, 0));
    TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("list"));
    TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("rows"));
    const std::string before = rig.saved();
    TEST_ASSERT_FALSE(rig.config.set("list.3", 7));    // past the list's end
    TEST_ASSERT_FALSE(rig.config.set("list.x", 7));    // a name in a list
    TEST_ASSERT_FALSE(rig.config.set("new.1", 7));     // a new list starts at 0
    TEST_ASSERT_FALSE(rig.config.set("a", 7));         // a section
    TEST_ASSERT_FALSE(rig.config.set("list", 7));      // a list
    TEST_ASSERT_FALSE(rig.config.set("a.b.c", 7));     // under a value
    TEST_ASSERT_FALSE(rig.config.set("new.0.1", 7));   // a new list's entry past 0
    // past the levels
    TEST_ASSERT_FALSE(rig.config.set("b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b.b", 7));
    TEST_ASSERT_FALSE(rig.config.set("a..c", 7));
    TEST_ASSERT_FALSE(rig.config.set("v", Config::VALUE_LIMIT));
    TEST_ASSERT_FALSE(rig.config.set("v", -Config::VALUE_LIMIT));
    TEST_ASSERT_FALSE(rig.config.set("v", NAN));
    TEST_ASSERT_FALSE(rig.config.set("v", INFINITY));
    TEST_ASSERT_EQUAL_STRING(before.c_str(), rig.saved().c_str());
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());

    Rig validated;
    validated.config.begin();
    TEST_ASSERT_FALSE(validated.config.set("unknown.key", 1));
    TEST_ASSERT_FALSE(validated.config.set("lighting.adapter_a", 7));
    TEST_ASSERT_FALSE(validated.config.set("lighting.adapter_a", 3.5));
    TEST_ASSERT_FALSE(validated.config.set("host.boot_film", 1));
    TEST_ASSERT_TRUE(validated.config.set("lighting.adapter_a", 4));
    TEST_ASSERT_TRUE(validated.config.set("audio.music_volume", 0.4));
    TEST_ASSERT_EQUAL_DOUBLE(4, validated.config.get("lighting.adapter_a", 3, 3, 6));
    TEST_ASSERT_EQUAL_DOUBLE(0.4, validated.config.get("audio.music_volume", 0, 0, 1));
    const std::string schemaValid = validated.saved();
    TEST_ASSERT_FALSE(validated.config.set("audio.music_volume", 2));
    TEST_ASSERT_EQUAL_STRING(schemaValid.c_str(), validated.saved().c_str());

    // A key of a list's entry takes the rule that writes the entry as #.
    Rig listed("ir:\n  channels:\n    - {channel: 3}\n");
    listed.config.begin();
    TEST_ASSERT_TRUE(listed.config.set("ir.channels.0.clear_build", 20));
    TEST_ASSERT_TRUE(listed.config.set("ir.channels.1.channel", 5));
    TEST_ASSERT_FALSE(listed.config.set("ir.channels.0.clear_build", 2000));
    TEST_ASSERT_FALSE(listed.config.set("ir.channels.x.clear_build", 20));
    TEST_ASSERT_EQUAL_DOUBLE(20, *listed.config.get("ir.channels.0.clear_build", 0, 1023));
    TEST_ASSERT_EQUAL_DOUBLE(5, *listed.config.get("ir.channels.1.channel", 0, 15));

    // A tree with one free entry refuses a key that needs two and takes one that needs one.
    std::vector<std::string> keys{"new.key", "last", "more"};
    for (uint32_t i = 0; i + 1 < Config::ENTRIES; ++i) {
        keys.push_back("k" + std::to_string(i));
    }
    Rig full(nullptr, numericRules(keys));
    full.config.begin();
    for (uint32_t i = 0; i + 1 < Config::ENTRIES; ++i) {
        TEST_ASSERT_TRUE(full.config.set(("k" + std::to_string(i)).c_str(), i));
    }
    const std::string filled = full.saved();
    TEST_ASSERT_FALSE(full.config.set("new.key", 1));
    TEST_ASSERT_EQUAL_STRING(filled.c_str(), full.saved().c_str());
    TEST_ASSERT_TRUE(full.config.set("last", 1));
    TEST_ASSERT_FALSE(full.config.set("more", 1));
}

// set-switch: a switch of the schema is set on and off and reads back, while a number key, an
// unknown key and a number on the switch are refused.
static void testSetSwitch() {
    Rig rig("host:\n  boot_film: true\n");
    rig.config.begin();
    TEST_ASSERT_TRUE(rig.config.setSwitch(ConfigKey::HOST_BOOT_FILM, false));
    TEST_ASSERT_FALSE(rig.config.get(ConfigKey::HOST_BOOT_FILM, true));
    TEST_ASSERT_TRUE(rig.config.setSwitch(ConfigKey::HOST_ANIMATED, false));
    TEST_ASSERT_FALSE(rig.config.get(ConfigKey::HOST_ANIMATED, true));
    TEST_ASSERT_TRUE(rig.config.setSwitch(ConfigKey::HOST_ANIMATED, true));
    TEST_ASSERT_TRUE(rig.config.get(ConfigKey::HOST_ANIMATED, false));
    TEST_ASSERT_FALSE(rig.config.setSwitch(ConfigKey::AUDIO_MUSIC_VOLUME, true));
    TEST_ASSERT_FALSE(rig.config.setSwitch("host.unknown", true));
    TEST_ASSERT_FALSE(rig.config.set(ConfigKey::HOST_BOOT_FILM, 1.0));
    TEST_ASSERT_FALSE(rig.config.get(ConfigKey::HOST_BOOT_FILM, true));
}

static void testRemove() {
    Rig rig(
        "list: [10, 11, 12, 13]\nsection:\n  a: 1\n  b: {c: 2}\nkept: 5\n",
        numericRules({"list.0", "list.1", "list.2", "list.3", "section.a", "section.b.c", "kept"}));
    rig.config.begin();
    rig.config.remove("list.1");
    TEST_ASSERT_EQUAL_UINT16(3, rig.config.count("list"));
    TEST_ASSERT_EQUAL_DOUBLE(10, *rig.config.get("list.0", 0, 100));
    TEST_ASSERT_EQUAL_DOUBLE(12, *rig.config.get("list.1", 0, 100));
    TEST_ASSERT_EQUAL_DOUBLE(13, *rig.config.get("list.2", 0, 100));
    TEST_ASSERT_FALSE(rig.config.get("list.3", 0, 100).has_value());
    rig.config.remove("section");
    TEST_ASSERT_FALSE(rig.config.get("section.a", 0, 100).has_value());
    TEST_ASSERT_FALSE(rig.config.get("section.b.c", 0, 100).has_value());
    rig.config.remove("nothing");
    rig.config.remove("list.9");
    TEST_ASSERT_EQUAL_DOUBLE(5, *rig.config.get("kept", 0, 100));
    TEST_ASSERT_TRUE(rig.config.set("list.3", 14));
    TEST_ASSERT_EQUAL_STRING("list: [10, 12, 13, 14]\nkept: 5\n", rig.saved().c_str());
}

static void testSave() {
    Rig rig("kept: 7\n"
            "ir:\n"
            "  channels:\n"
            "    - {channel: 0, order: 1}\n"
            "    - {channel: 1, order: 0}\n",
            numericRules({"kept", "ir.channels.0.channel", "ir.channels.0.order",
                          "ir.channels.1.channel", "ir.channels.1.order"}));
    rig.config.begin();
    TEST_ASSERT_TRUE(rig.config.saveStatus() == FileStatus::IDLE);
    rig.config.remove("ir.channels");
    TEST_ASSERT_TRUE(rig.config.set("ir.channels.0.channel", 2));
    TEST_ASSERT_TRUE(rig.config.set("ir.channels.0.order", 0));
    TEST_ASSERT_TRUE(rig.config.set("ir.channels.1.channel", 3));
    TEST_ASSERT_TRUE(rig.config.set("ir.channels.1.order", 1));
    TEST_ASSERT_TRUE(rig.config.save());
    TEST_ASSERT_TRUE(rig.config.saveStatus() == FileStatus::PENDING);
    rig.storage.serveAll();
    TEST_ASSERT_TRUE(rig.config.saveStatus() == FileStatus::SUCCEEDED);
    TEST_ASSERT_EQUAL_STRING("kept: 7\n"
                             "ir:\n"
                             "  channels:\n"
                             "    - {channel: 2, order: 0}\n"
                             "    - {channel: 3, order: 1}\n",
                             rig.card.files[PATH].c_str());
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
}

static void testRoundTrip() {
    const RuleSet table = rules(
        {numericRule("data.empty"), numericRule("data.values.0"), numericRule("data.values.1"),
         numericRule("data.values.2"), numericRule("data.sections.0.a"),
         numericRule("data.sections.0.b"), numericRule("data.sections.1.nested.c"),
         numericRule("data.lists.0.0"), numericRule("data.lists.0.1"),
         numericRule("data.lists.1.0"), numericRule("data.negative"), switchRule("data.switch")});
    const char contents[] = "data:\n"
                            "  empty: ~\n"
                            "  values: [1, 2, 3]\n"
                            "  sections:\n"
                            "    - {a: 1, b: 2}\n"
                            "    - nested:\n"
                            "        c: 2\n"
                            "  lists:\n"
                            "    - [1, 2]\n"
                            "    - [5]\n"
                            "  negative: -3\n"
                            "  switch: false\n";
    Rig first(contents, table);
    first.config.begin();
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
    const std::string text = first.saved();
    TEST_ASSERT_TRUE(text.find("  empty: ~\n") != std::string::npos);
    TEST_ASSERT_TRUE(text.find("  values: [1, 2, 3]\n") != std::string::npos);
    TEST_ASSERT_TRUE(text.find("    - {a: 1, b: 2}\n") != std::string::npos);
    Rig second(text.c_str(), table);
    second.config.begin();
    TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
    TEST_ASSERT_EQUAL_STRING(text.c_str(), second.saved().c_str());
    TEST_ASSERT_EQUAL_DOUBLE(2, *second.config.get("data.sections.1.nested.c", 0, 10));
    TEST_ASSERT_EQUAL_DOUBLE(2, *second.config.get("data.lists.0.1", 0, 10));
    TEST_ASSERT_EQUAL_DOUBLE(-3, *second.config.get("data.negative", -10, 10));
    TEST_ASSERT_EQUAL_UINT16(2, second.config.count("data.sections"));
}

static void testSaveBusy() {
    Rig rig("a: 1\n", numericRules({"a"}));
    rig.config.begin();
    TEST_ASSERT_TRUE(rig.config.set("a", 2));
    TEST_ASSERT_TRUE(rig.config.save());
    TEST_ASSERT_TRUE(rig.config.set("a", 3));
    TEST_ASSERT_FALSE(rig.config.save());
    rig.storage.serveAll();
    TEST_ASSERT_EQUAL_STRING("a: 2\n", rig.card.files[PATH].c_str());
    TEST_ASSERT_EQUAL_STRING("a: 3\n", rig.saved().c_str());
}

static void testSaveFull() {
    std::vector<std::string> keys{"a"};
    for (uint32_t i = 0; i < Config::ENTRIES - 1; ++i) {
        const std::string key = "setting_long_name_" + std::to_string(i % 10);
        const std::string section = "section_" + std::to_string(i / 10);
        keys.push_back(section + "." + key);
    }
    Rig rig("a: 1\n", numericRules(keys));
    rig.config.begin();
    for (uint32_t i = 0; i < Config::ENTRIES - 1; ++i) {
        const std::string key = "setting_long_name_" + std::to_string(i % 10);
        const std::string section = "section_" + std::to_string(i / 10);
        rig.config.set((section + "." + key).c_str(), 123456789.123456);
    }
    TEST_ASSERT_FALSE(rig.config.save());
    rig.storage.serveAll();
    TEST_ASSERT_TRUE(rig.config.saveStatus() == FileStatus::IDLE);
    TEST_ASSERT_EQUAL_STRING("a: 1\n", rig.card.files[PATH].c_str());
    TEST_ASSERT_TRUE(newLines().find("W config the settings take more than 8192 bytes") !=
                     std::string::npos);
}

static void testWrite() {
    Rig rig("a: 1\n"
            "b:\n"
            "  c: 2\n",
            numericRules({"a", "b.c"}));
    rig.config.begin();
    char text[64];
    size_t bytes = 0;
    TEST_ASSERT_TRUE(rig.config.write(text, sizeof text, bytes));
    TEST_ASSERT_EQUAL_STRING(rig.saved().c_str(), std::string(text, bytes).c_str());
    TEST_ASSERT_EQUAL_STRING("a: 1\nb:\n  c: 2\n", std::string(text, bytes).c_str());
    bytes = 7;
    TEST_ASSERT_FALSE(rig.config.write(text, 4, bytes));
    TEST_ASSERT_EQUAL_size_t(0, bytes);

    Rig rejected("a: [\n", numericRules({"a"}));
    rejected.config.begin();
    bytes = 7;
    TEST_ASSERT_TRUE(rejected.config.write(text, sizeof text, bytes));
    TEST_ASSERT_EQUAL_size_t(0, bytes);
}

// free-names: a section of free names whose entries take a number or a list of numbers, a choice
// and lists of texts under free names.
static void testFreeNames() {
    const auto freeRules = [] {
        return rules({{"a.*", ConfigRuleKind::INTEGER, 0, 9},
                      {"a.*.#", ConfigRuleKind::INTEGER, 0, 9},
                      {"b", ConfigRuleKind::CHOICE, 0, 0, "X|Y"},
                      {"g.*.#", ConfigRuleKind::TEXT, 0, 0}});
    };
    {
        Rig rig("a:\n  p: 1\n  q: [2, 3]\nb: X\ng:\n  r: [p, q]\n", freeRules());
        rig.config.begin();
        TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
        TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("a"));
        TEST_ASSERT_EQUAL_UINT16(2, rig.config.count("a.q"));
        char out[8];
        TEST_ASSERT_TRUE(rig.config.name("a", 1, out, sizeof out));
        TEST_ASSERT_EQUAL_STRING("q", out);
        TEST_ASSERT_FALSE(rig.config.name("a", 2, out, sizeof out));
        TEST_ASSERT_FALSE(rig.config.name("b", 0, out, sizeof out));
        TEST_ASSERT_FALSE(rig.config.name("a.q", 0, out, sizeof out));
        TEST_ASSERT_EQUAL_DOUBLE(1, *rig.config.get("a.p", 0, 9));
        TEST_ASSERT_EQUAL_DOUBLE(3, *rig.config.get("a.q.1", 0, 9));
        TEST_ASSERT_TRUE(rig.config.text("b", out, sizeof out));
        TEST_ASSERT_EQUAL_STRING("X", out);
        TEST_ASSERT_TRUE(rig.config.text("g.r.1", out, sizeof out));
        TEST_ASSERT_EQUAL_STRING("q", out);
        TEST_ASSERT_FALSE(rig.config.text("a.q", out, sizeof out));
        TEST_ASSERT_EQUAL_STRING("", out);
        TEST_ASSERT_FALSE(rig.config.text("missing", out, sizeof out));
        TEST_ASSERT_EQUAL_STRING("", newLines().c_str());
        char tiny[1];
        TEST_ASSERT_FALSE(rig.config.text("b", tiny, sizeof tiny));
        TEST_ASSERT_TRUE(newLines().find("W config b holds a text of 1 bytes or more") !=
                         std::string::npos);
    }
    const char* const files[] = {"b: Z\n", "a:\n  p: x\n", "g:\n  r: 5\n", "a: [1]\n",
                                 "a:\n  p: [1, [2]]\n"};
    const char* const problems[] = {": b: not one of the choices", ": a.p: not a number",
                                    ": g.r: expected a section", ": a.0: unknown key",
                                    ": a.p.1: expected a value"};
    for (uint8_t i = 0; i < 5; ++i) {
        Rig rig(files[i], freeRules());
        rig.config.begin();
        const std::string lines = newLines();
        TEST_ASSERT_TRUE_MESSAGE(lines.find(problems[i]) != std::string::npos, problems[i]);
        TEST_ASSERT_EQUAL_UINT32(1, lineCount(lines));
        TEST_ASSERT_TRUE(rig.config.source() == Config::Source::FILE);
    }
}

int main() {
    logger.begin(LogFileStart{}, LogFileStart{});
    UNITY_BEGIN();
    RUN_TEST(testDefaults);
    RUN_TEST(testValues);
    RUN_TEST(testClamp);
    RUN_TEST(testWrong);
    RUN_TEST(testSwitches);
    RUN_TEST(testNumbers);
    RUN_TEST(testLimits);
    RUN_TEST(testSchema);
    RUN_TEST(testLenient);
    RUN_TEST(testFreeNames);
    RUN_TEST(testSet);
    RUN_TEST(testSetSwitch);
    RUN_TEST(testRemove);
    RUN_TEST(testSave);
    RUN_TEST(testRoundTrip);
    RUN_TEST(testSaveBusy);
    RUN_TEST(testSaveFull);
    RUN_TEST(testWrite);
    RUN_TEST(testSource);
    return UNITY_END();
}

#include "config.h"
#include "components/config-keys.h"
#include "logging/debug-log.h"
#include "logging/logger.h"
#include <ctype.h>
#include <limits>
#include <math.h>
#include <stdio.h>
#include <string.h>

constexpr char WHO[] = "config";   // the writer's name in the log
constexpr uint8_t BASE = 10;
constexpr uint8_t DECIMALS = 6;               // config.md: set() keeps six decimal places
constexpr uint64_t DECIMAL_SCALE = 1000000;   // 10 to the power of DECIMALS
constexpr size_t NUMBER_BYTES = 24;           // the longest number set() writes, with its end
constexpr size_t INDEX_BYTES = sizeof "65535";
constexpr size_t RANGE_BYTES = NUMBER_BYTES * 2 + sizeof "outside  to ";

/// Writes a number with up to DECIMALS decimal places and without trailing zeros.
///
/// printf() takes memory from the heap for the first floats it formats, which the firmware avoids
/// after the start.
///
/// @param v    Lies below VALUE_LIMIT in magnitude.
/// @param out  Takes the text, such as "-0.25".
/// @return     False where @p v lies outside.
static bool formatNumber(double v, char (&out)[NUMBER_BYTES]) {
    if (!(fabs(v) < Config::VALUE_LIMIT)) {
        return false;
    }
    const uint64_t scaled = uint64_t(llround(fabs(v) * double(DECIMAL_SCALE)));
    char reversed[NUMBER_BYTES];
    size_t n = 0;
    uint64_t whole = scaled / DECIMAL_SCALE;
    do {
        reversed[n++] = char('0' + whole % BASE);
        whole /= BASE;
    } while (whole != 0);
    size_t at = 0;
    if (v < 0 && scaled != 0) {
        out[at++] = '-';
    }
    while (n > 0) {
        out[at++] = reversed[--n];
    }
    uint64_t fraction = scaled % DECIMAL_SCALE;
    if (fraction != 0) {
        char digits[DECIMALS];
        for (uint8_t i = DECIMALS; i > 0; --i) {
            digits[i - 1] = char('0' + fraction % BASE);
            fraction /= BASE;
        }
        uint8_t last = DECIMALS;
        while (digits[last - 1] == '0') {
            --last;
        }
        out[at++] = '.';
        for (uint8_t i = 0; i < last; ++i) {
            out[at++] = digits[i];
        }
    }
    out[at] = '\0';
    return true;
}

/// Gets a number as text for a log line, which formats no float.
static const char* shown(double v, char (&out)[NUMBER_BYTES]) {
    if (!formatNumber(v, out)) {
        snprintf(out, sizeof out, "%s", v < 0 ? "-huge" : "huge");
    }
    return out;
}

namespace {

/// Writes what the tree finds in the file into the log, with the file's path and the place.
class LogReport final : public YamlTree::Report {
public:
    explicit LogReport(const char* path) : path(path) {}

    void found(const YamlTree::Problem& p) override {
        ++problemCount;
        logWarning(WHO, "%s:%lu:%lu: %s%s", path, static_cast<unsigned long>(p.line),
                   static_cast<unsigned long>(p.column), p.text,
                   p.broken ? ", every setting at its default" : "");
    }

    size_t problems() const { return problemCount; }

private:
    const char* const path;
    size_t problemCount = 0;
};

}   // namespace

static bool matches(const char* text, const char* name);
static bool isSwitch(const char* text);

namespace {

/// How a rule's key stands to the key of an entry of the file
enum class Fit : uint8_t { NONE, BELOW, SAME };

}   // namespace

/// Compares a rule's key with the key of an entry of the file, name by name.
///
/// A name * of the rule takes any name of a section, and a name # takes any entry of a list.
///
/// @param rule   The rule's key.
/// @param key    The entry's key, in which a list's entries stand as their numbers.
/// @param lists  Bit n is set where the key's name n is the number of a list's entry.
/// @return       SAME where the rule names the entry, BELOW where it names an entry under it.
static Fit fit(const char* rule, const char* key, uint32_t lists) {
    for (uint8_t level = 0;; ++level) {
        const char* ruleDot = strchr(rule, '.');
        const char* keyDot = strchr(key, '.');
        const size_t ruleLength = ruleDot != nullptr ? size_t(ruleDot - rule) : strlen(rule);
        const size_t keyLength = keyDot != nullptr ? size_t(keyDot - key) : strlen(key);
        const bool entry = ((lists >> level) & 1u) != 0;
        bool same = false;
        if (ruleLength == 1 && rule[0] == '#') {
            same = entry;
        } else if (ruleLength == 1 && rule[0] == '*') {
            same = !entry;
        } else {
            // A literal name takes a section's name or, as its number, a list's entry.
            same = ruleLength == keyLength && memcmp(rule, key, keyLength) == 0;
        }
        if (!same) {
            return Fit::NONE;
        }
        if (keyDot == nullptr) {
            return ruleDot == nullptr ? Fit::SAME : Fit::BELOW;
        }
        if (ruleDot == nullptr) {
            return Fit::NONE;
        }
        rule = ruleDot + 1;
        key = keyDot + 1;
    }
}

/// Gets whether a text is one of the choices of a rule.
///
/// @param choices  The texts the rule takes, joined by |.
static bool chosen(const char* text, const char* choices) {
    const size_t length = strlen(text);
    const char* at = choices;
    while (at != nullptr) {
        const char* bar = strchr(at, '|');
        const size_t n = bar != nullptr ? size_t(bar - at) : strlen(at);
        if (n == length && memcmp(at, text, n) == 0) {
            return true;
        }
        at = bar != nullptr ? bar + 1 : nullptr;
    }
    return false;
}

namespace {

/// Holds the names of a key, split at its dots.
struct KeyNames {
    const char* start[YamlTree::LEVELS] = {};
    size_t length[YamlTree::LEVELS] = {};
    uint8_t count = 0;

    /// Splits a key.
    ///
    /// @return  False for an empty key, an empty name, and a key of more names than a tree has
    ///          levels.
    bool split(const char* key) {
        count = 0;
        const char* at = key;
        for (;;) {
            if (count == YamlTree::LEVELS) {
                return false;
            }
            const char* dot = strchr(at, '.');
            const size_t n = dot != nullptr ? size_t(dot - at) : strlen(at);
            if (n == 0) {
                return false;
            }
            start[count] = at;
            length[count] = n;
            ++count;
            if (dot == nullptr) {
                return true;
            }
            at = dot + 1;
        }
    }
};

}   // namespace

void Config::begin() {
    const std::lock_guard<std::mutex> hold(mutex);
    tree.clear();
    from = Source::REJECTED;
    FileRequest r;
    files.openFull(path).read(0, buffer, sizeof buffer, r);
    if (!r.wait()) {
        logWarning(WHO, "%s unreadable, every setting at its default", path);
        return;
    }
    if (r.fileSize() > sizeof buffer) {
        logWarning(WHO, "%s larger than %u bytes, every setting at its default", path,
                   unsigned(FILE_BYTES));
        return;
    }
    if (r.bytes() == 0) {
        from = Source::MISSING;
        logInfo(WHO, "%s missing or empty, every setting at its default", path);
        return;
    }
    LogReport report(path);
    const bool parsed = tree.parse(buffer, r.bytes(), report, YamlTree::Names::WORDS);
    if (!parsed || report.problems() != 0 || !checkSchema()) {
        tree.clear();
        logWarning(WHO, "%s does not match the schema, every setting at its default", path);
        return;
    }
    from = Source::FILE;
}

bool Config::checkSchema() {
    bool valid = true;
    struct Step {
        YamlTree::Id parent;
        YamlTree::Id next;
        uint16_t index;
        size_t keyLength;
        uint32_t lists;   // bit n set where the key's name n is the number of a list's entry
    };
    static_assert(YamlTree::LEVELS <= std::numeric_limits<uint32_t>::digits,
                  "Step::lists has a bit for each level");
    Step steps[YamlTree::LEVELS];
    size_t depth = 1;
    steps[0] = {tree.root(), tree.first(tree.root()), 0, 0, 0};
    while (depth > 0) {
        Step& step = steps[depth - 1];
        const YamlTree::Id child = step.next;
        if (child == YamlTree::NONE) {
            --depth;
            continue;
        }
        step.next = tree.next(child);
        const uint16_t index = step.index++;
        size_t keyLength = step.keyLength;
        char range[RANGE_BYTES];
        if (keyLength != 0) {
            buffer[keyLength++] = '.';
        }
        if (tree.kind(step.parent) == YamlTree::Kind::LIST) {
            char name[INDEX_BYTES];
            snprintf(name, sizeof name, "%u", unsigned(index));
            const size_t length = strlen(name);
            if (keyLength + length >= sizeof buffer) {
                valid = false;
                logWarning(WHO, "%s:%lu:%lu: config key is too long", path,
                           static_cast<unsigned long>(tree.line(child)),
                           static_cast<unsigned long>(tree.column(child)));
                buffer[step.keyLength] = '\0';
                continue;
            }
            memcpy(buffer + keyLength, name, length);
            keyLength += length;
        } else {
            const char* name = tree.name(child);
            const size_t length = strlen(name);
            if (keyLength + length >= sizeof buffer) {
                valid = false;
                logWarning(WHO, "%s:%lu:%lu: config key is too long", path,
                           static_cast<unsigned long>(tree.line(child)),
                           static_cast<unsigned long>(tree.column(child)));
                buffer[step.keyLength] = '\0';
                continue;
            }
            memcpy(buffer + keyLength, name, length);
            keyLength += length;
        }
        buffer[keyLength] = '\0';

        const ConfigRule* rule = nullptr;
        bool hasChildren = false;
        for (size_t i = 0; i < ruleCount; ++i) {
            const Fit f = fit(rules[i].key, buffer, step.lists);
            if (f == Fit::SAME && rule == nullptr) {
                rule = &rules[i];
            } else if (f == Fit::BELOW) {
                hasChildren = true;
            }
        }

        // A key may take a value as well as a list, such as a lamp of one LED or of several.
        const bool isValue = tree.kind(child) == YamlTree::Kind::VALUE;
        const char* problem = nullptr;
        if (rule == nullptr && !hasChildren) {
            problem = "unknown key";
        } else if (!isValue) {
            if (!hasChildren) {
                problem = "expected a value";
            }
        } else if (rule == nullptr) {
            problem = "expected a section";
        } else if (!YamlTree::isUnset(tree.text(child))) {
            // Any text passes a TEXT rule, since the part that reads the name checks it.
            if (rule->kind == ConfigRuleKind::SWITCH) {
                if (!isSwitch(tree.text(child))) {
                    problem = "not a switch";
                }
            } else if (rule->kind == ConfigRuleKind::CHOICE) {
                if (!chosen(tree.text(child), rule->choices)) {
                    problem = "not one of the choices";
                }
            } else if (rule->kind != ConfigRuleKind::TEXT) {
                double value = 0;
                if (!YamlTree::readNumber(tree.text(child), value)) {
                    problem = "not a number";
                } else if (rule->kind == ConfigRuleKind::INTEGER && floor(value) != value) {
                    problem = "not a whole number";
                } else if (value < rule->minimum || value > rule->maximum) {
                    char minimum[NUMBER_BYTES];
                    char maximum[NUMBER_BYTES];
                    snprintf(range, sizeof range, "outside %s to %s", shown(rule->minimum, minimum),
                             shown(rule->maximum, maximum));
                    problem = range;
                }
            }
        }

        if (problem != nullptr) {
            valid = false;
            logWarning(WHO, "%s:%lu:%lu: %s: %s", path,
                       static_cast<unsigned long>(tree.line(child)),
                       static_cast<unsigned long>(tree.column(child)), buffer, problem);
        } else if (!isValue) {
            if (depth == YamlTree::LEVELS) {
                valid = false;
                logWarning(WHO, "%s:%lu:%lu: %s: config nesting is too deep", path,
                           static_cast<unsigned long>(tree.line(child)),
                           static_cast<unsigned long>(tree.column(child)), buffer);
            } else {
                // The entries of a list stand at the next level, as their numbers.
                const bool list = tree.kind(child) == YamlTree::Kind::LIST;
                steps[depth] = {child, tree.first(child), 0, keyLength,
                                step.lists | (list ? 1u << depth : 0u)};
                ++depth;
            }
        }
    }
    return valid;
}

double Config::get(const char* key, double fallback, double min, double max) const {
    const std::lock_guard<std::mutex> hold(mutex);
    const YamlTree::Id at = tree.find(key);
    if (at == YamlTree::NONE) {
        char text[NUMBER_BYTES];
        logInfo(WHO, "%s missing, %s taken", key, shown(fallback, text));
        return fallback;
    }
    return number(key, at, &fallback, min, max).value_or(fallback);
}

std::optional<double> Config::get(const char* key, double min, double max) const {
    const std::lock_guard<std::mutex> hold(mutex);
    return number(key, tree.find(key), nullptr, min, max);
}

/// Gets whether a text names a value, ignoring the case of its letters.
static bool matches(const char* text, const char* name) {
    for (; *text != '\0' && *name != '\0'; ++text, ++name) {
        if (tolower(static_cast<unsigned char>(*text)) != *name) {
            return false;
        }
    }
    return *text == *name;
}

static bool isSwitch(const char* text) {
    return matches(text, "true") || matches(text, "false");
}

bool Config::get(const char* key, bool fallback) const {
    const std::lock_guard<std::mutex> hold(mutex);
    const char* const shownFallback = fallback ? "true" : "false";
    const YamlTree::Id at = tree.find(key);
    if (at == YamlTree::NONE) {
        logInfo(WHO, "%s missing, %s taken", key, shownFallback);
        return fallback;
    }
    const char* text = tree.text(at);
    if (tree.kind(at) == YamlTree::Kind::VALUE && YamlTree::isUnset(text)) {
        return fallback;
    }
    if (tree.kind(at) == YamlTree::Kind::VALUE && isSwitch(text)) {
        return matches(text, "true");
    }
    logWarning(WHO, "%s holds no switch, %s taken", key, shownFallback);
    return fallback;
}

uint16_t Config::count(const char* key) const {
    const std::lock_guard<std::mutex> hold(mutex);
    const YamlTree::Id at = tree.find(key);
    if (at == YamlTree::NONE || tree.kind(at) == YamlTree::Kind::VALUE) {
        return 0;
    }
    return tree.count(at);
}

/// Copies a text with its end into @p out.
///
/// @return  False where it does not fit, which leaves @p out empty.
static bool copyText(const char* text, char* out, size_t room) {
    const size_t length = strlen(text);
    if (room == 0) {
        return false;
    }
    if (length >= room) {
        out[0] = '\0';
        return false;
    }
    memcpy(out, text, length + 1);
    return true;
}

bool Config::name(const char* key, uint16_t i, char* out, size_t room) const {
    const std::lock_guard<std::mutex> hold(mutex);
    const YamlTree::Id at = tree.find(key);
    if (at == YamlTree::NONE || tree.kind(at) != YamlTree::Kind::SECTION) {
        DEBUG_LOG("Config::name: %s holds no section\n", key);
        return false;
    }
    YamlTree::Id entry = tree.first(at);
    for (uint16_t k = 0; k < i && entry != YamlTree::NONE; ++k) {
        entry = tree.next(entry);
    }
    if (entry == YamlTree::NONE) {
        DEBUG_LOG("Config::name: %s holds no entry %u\n", key, unsigned(i));
        return false;
    }
    if (!copyText(tree.name(entry), out, room)) {
        DEBUG_LOG("Config::name: entry %u of %s takes more than %u bytes\n", unsigned(i), key,
                  unsigned(room));
        return false;
    }
    return true;
}

bool Config::text(const char* key, char* out, size_t room) const {
    const std::lock_guard<std::mutex> hold(mutex);
    const YamlTree::Id at = tree.find(key);
    if (at == YamlTree::NONE || tree.kind(at) != YamlTree::Kind::VALUE ||
        YamlTree::isUnset(tree.text(at))) {
        if (room != 0) {
            out[0] = '\0';
        }
        return false;
    }
    if (!copyText(tree.text(at), out, room)) {
        logWarning(WHO, "%s holds a text of %u bytes or more", key, unsigned(room));
        return false;
    }
    return true;
}

/// Finds the rule that names a key a caller sets.
///
/// A name of digits in the key stands for an entry of a list, which a rule writes as #.
///
/// @return  The first rule written as the key, otherwise the first that fits it, nullptr where
///          none does.
static const ConfigRule* ruleFor(const ConfigRule* rules, size_t count, const char* key) {
    for (size_t i = 0; i < count; ++i) {
        if (strcmp(rules[i].key, key) == 0) {
            return &rules[i];
        }
    }
    uint32_t lists = 0;
    uint8_t level = 0;
    bool digits = true;
    bool empty = true;
    for (const char* c = key;; ++c) {
        if (*c == '.' || *c == '\0') {
            if (digits && !empty && level < YamlTree::LEVELS) {
                lists |= 1u << level;
            }
            if (*c == '\0') {
                break;
            }
            level = uint8_t(level + 1);
            digits = true;
            empty = true;
            continue;
        }
        empty = false;
        digits = digits && *c >= '0' && *c <= '9';
    }
    for (size_t i = 0; i < count; ++i) {
        if (fit(rules[i].key, key, lists) == Fit::SAME) {
            return &rules[i];
        }
    }
    return nullptr;
}

bool Config::set(const char* key, double value) {
    char text[NUMBER_BYTES];
    if (!formatNumber(value, text)) {
        DEBUG_LOG("Config::set: %s refused, the value lies past the limit\n", key);
        return false;
    }
    const ConfigRule* rule = ruleFor(rules, ruleCount, key);
    const bool numeric = rule != nullptr && (rule->kind == ConfigRuleKind::INTEGER ||
                                             rule->kind == ConfigRuleKind::NUMBER);
    if (!numeric || value < rule->minimum || value > rule->maximum ||
        (rule->kind == ConfigRuleKind::INTEGER && floor(value) != value)) {
        DEBUG_LOG("Config::set: %s refused, the value does not match the schema\n", key);
        return false;
    }
    const std::lock_guard<std::mutex> hold(mutex);
    const YamlTree::Id at = make(key, strlen(text) + 1);
    // make() has made room for the text, so setText() takes it.
    return at != YamlTree::NONE && tree.setText(at, text);
}

bool Config::setSwitch(const char* key, bool on) {
    const ConfigRule* rule = ruleFor(rules, ruleCount, key);
    if (rule == nullptr || rule->kind != ConfigRuleKind::SWITCH) {
        DEBUG_LOG("Config::setSwitch: %s refused, it is no switch of the schema\n", key);
        return false;
    }
    const char* text = on ? "true" : "false";
    const std::lock_guard<std::mutex> hold(mutex);
    const YamlTree::Id at = make(key, strlen(text) + 1);
    // make() has made room for the text, so setText() takes it.
    return at != YamlTree::NONE && tree.setText(at, text);
}

void Config::remove(const char* key) {
    const std::lock_guard<std::mutex> hold(mutex);
    const YamlTree::Id at = tree.find(key);
    if (at != YamlTree::NONE) {
        tree.remove(at);
    }
}

bool Config::save() {
    const std::lock_guard<std::mutex> hold(mutex);
    if (saving.status() == FileStatus::PENDING) {
        DEBUG_LOG("Config::save: refused, the previous save is still being written\n");
        return false;
    }
    size_t bytes = 0;
    if (!tree.write(buffer, sizeof buffer, bytes)) {
        logWarning(WHO, "the settings take more than %u bytes, %s left as it was",
                   unsigned(FILE_BYTES), path);
        return false;
    }
    files.openFull(path).rewrite(buffer, bytes, saving);
    return true;
}

bool Config::write(char* out, size_t room, size_t& bytes) const {
    const std::lock_guard<std::mutex> hold(mutex);
    bytes = 0;
    if (!tree.write(out, room, bytes)) {
        DEBUG_LOG("Config::write: the text takes more than %u bytes\n", unsigned(room));
        bytes = 0;
        return false;
    }
    return true;
}

std::optional<double> Config::number(const char* key, YamlTree::Id at, const double* fallback,
                                     double min, double max) const {
    if (at == YamlTree::NONE) {
        return std::nullopt;
    }
    const bool value = tree.kind(at) == YamlTree::Kind::VALUE;
    if (value && YamlTree::isUnset(tree.text(at))) {
        return std::nullopt;
    }
    double v = 0;
    if (!value || !YamlTree::readNumber(tree.text(at), v)) {
        char text[NUMBER_BYTES];
        if (fallback != nullptr) {
            logWarning(WHO, "%s holds no number, %s taken", key, shown(*fallback, text));
        } else {
            logWarning(WHO, "%s holds no number, left unset", key);
        }
        return std::nullopt;
    }
    const double held = v < min ? min : (v > max ? max : v);
    if (held < v || held > v) {
        char low[NUMBER_BYTES];
        char high[NUMBER_BYTES];
        char taken[NUMBER_BYTES];
        logWarning(WHO, "%s holds %s, outside %s to %s, %s taken", key, tree.text(at),
                   shown(min, low), shown(max, high), shown(held, taken));
    }
    return held;
}

YamlTree::Id Config::make(const char* key, size_t textBytes) {
    KeyNames names;
    if (!names.split(key)) {
        DEBUG_LOG("Config::set: %s refused, an empty name or more than %u names\n", key,
                  unsigned(YamlTree::LEVELS));
        return YamlTree::NONE;
    }
    // The first pass finds the names that stand already and checks the ones to add, so a refusal
    // leaves the tree as it was.
    YamlTree::Id at = tree.root();
    uint8_t standing = 0;
    for (; standing < names.count; ++standing) {
        const YamlTree::Id c = tree.child(at, names.start[standing], names.length[standing]);
        if (c == YamlTree::NONE) {
            break;
        }
        at = c;
    }
    if (standing == names.count) {
        if (tree.kind(at) != YamlTree::Kind::VALUE) {
            DEBUG_LOG("Config::set: %s refused, it names a section or a list\n", key);
            return YamlTree::NONE;
        }
        return tree.fits(0, textBytes) ? at : YamlTree::NONE;
    }
    if (tree.kind(at) == YamlTree::Kind::VALUE) {
        DEBUG_LOG("Config::set: %s refused, a name of it holds a value\n", key);
        return YamlTree::NONE;
    }
    size_t bytes = textBytes;
    for (uint8_t i = standing; i < names.count; ++i) {
        uint32_t number = 0;
        const bool inList = i == standing
                                ? tree.kind(at) == YamlTree::Kind::LIST
                                : YamlTree::readIndex(names.start[i], names.length[i], number);
        // A list grows only at its end, so a new entry's number is the list's count. A new list
        // starts at 0.
        const uint16_t end = i == standing ? tree.count(at) : 0;
        if (inList &&
            (!YamlTree::readIndex(names.start[i], names.length[i], number) || number != end)) {
            DEBUG_LOG("Config::set: %s refused, a list's entry past its end\n", key);
            return YamlTree::NONE;
        }
        bytes += inList ? 0 : names.length[i] + 1;
    }
    if (!tree.fits(uint16_t(names.count - standing), bytes)) {
        DEBUG_LOG("Config::set: %s refused, the tree has no room\n", key);
        return YamlTree::NONE;
    }
    for (uint8_t i = standing; i < names.count; ++i) {
        uint32_t number = 0;
        const YamlTree::Kind kind =
            i + 1 == names.count ? YamlTree::Kind::VALUE
            : YamlTree::readIndex(names.start[i + 1], names.length[i + 1], number)
                ? YamlTree::Kind::LIST
                : YamlTree::Kind::SECTION;
        at = tree.add(at, names.start[i], names.length[i], kind);
    }
    return at;
}

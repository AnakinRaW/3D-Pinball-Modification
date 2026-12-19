// SlideReader fills a slide's widgets from the tree of its file, a game's slide or a host's
// layout, and names every mistake with the file, the line and the column. Its tables of widget
// kinds and keys are the rules the file follows, from which the Arcade writes the JSON Schema of
// its editor.
//
//   page:
//     - card:                        # a kind of KINDS, which holds the widget's keys
//         name: card                 # found by this name
//         tone: fault
//         title: 2 FAULTS AT START
//         width: 292                 # pixels, a share such as 100%, or content
//         h_align: center            # left, center, right or stretch
//         margin: [0, 8]             # from the edges it aligns to: left and right, top and bottom
//         children:                  # a rect, a stack, a card or a backdrop holds widgets
//           - label: {text: "Score {score}", font: display, size: 20, color: gold}
//
// A template holds its one widget under template in place of the list under page.
//
// Design: docs/firmware/game-files.md, Screen.
#pragma once
#include "components/file-report.h"
#include "components/slide.h"
#include "components/yaml-tree.h"
#include <stddef.h>
#include <stdint.h>

class SlideReader {
public:
    /// What a file holds: a game's slide, a host's layout, which takes the host's widgets and keys
    /// as well, or a template, which holds the widgets of a game's control as a slide does, all
    /// inside one widget.
    enum class Format : uint8_t { SLIDE, HOST, TEMPLATE };

    /// What a key's value is.
    enum class Value : uint8_t {
        NUMBER,        // a whole number from min to max
        SIZE,          // pixels from min to max, a share such as "50%", or "content"
        TEXT,          // any text
        CHOICE,        // one of the key's choices
        FLAG,          // true or false
        COLOR,         // a color of the host's palette by its name
        FONT,          // one of the host's fonts by its name
        FONT_SIZE,     // one of the sizes of the widget's font, in pixels
        SPACING,       // pixels from min to max for all four sides, or a list of two or four
        FILES,         // a list of picture files
        CHILDREN,      // a list of widgets inside this one
        ANIMATION,     // a section of ANIMATION_KEYS
        TRANSITIONS,   // a section of animations, each under the name its view starts it by
        STATES,        // a section of the widget's keys for each state of STATE_NAMES
        TEMPLATE,      // the name of a template file
    };

    /// A key's value as the reader read it.
    struct Reading {
        int32_t number = 0;      // NUMBER, SIZE, FLAG as 0 or 1, CHOICE's place, COLOR as 0xRRGGBB
        const char* text = "";   // TEXT, kept in the layout
        Spacing spacing;         // SPACING
    };

    /// Puts a key's value into a widget.
    using Setter = void (*)(SlideWidget& w, const Reading& v);

    /// Puts a key's value into an animation.
    using Mover = void (*)(WidgetAnimation& a, const Reading& v);

    /// One key a widget or an animation takes.
    struct Key {
        const char* name;
        Value value;
        int32_t min;
        int32_t max;
        const char* const* choices;   // CHOICE only, nullptr otherwise
        uint8_t choiceCount;
        bool host;           // a host's file only
        const char* about;   // what the key sets, for the editor
        // A widget's key: puts its value, nullptr where the reader puts a font, a size, widgets,
        // frames, an animation or transitions.
        Setter set;
        Mover move;   // an animation's key: puts its value
    };

    /// One kind of widget with the keys it takes beside COMMON_KEYS.
    struct Kind {
        const char* name;
        WidgetKind kind;
        const Key* const* keys;
        uint8_t keyCount;
        bool host;   // a host's file only
        const char* about;
    };

    /// A widget that a host's view builds another host's file inside, such as the ring of the game
    /// choice, which holds a card for each game. The widget names the file with content.
    struct Content {
        const char* widget;
        /// Gets whether a file holds what the view fills inside the widget.
        bool (*fits)(const char* file);
    };

    /// What a host's view needs of its layout: the widgets it fills by name, the actions that
    /// on_press may name, in the order of the view's Action values, and the widgets it builds
    /// another file inside. An action without a name, nullptr, is one no press reports. Every
    /// action with a name needs a widget that names it.
    struct Contract {
        const char* const* widgets;
        uint8_t widgetCount;
        const char* const* actions;
        uint8_t actionCount;
        const Content* contents = nullptr;
        uint8_t contentCount = 0;
    };

    /// Gives the reader the template a control of a slide takes its widgets from.
    class Templates {
    public:
        /// Gets the layout of a template file by its name.
        ///
        /// @param name  The template's name, such as "players".
        /// @return      nullptr where there is no such template.
        virtual const SlideLayout* find(const char* name) = 0;

    protected:
        ~Templates() = default;
    };

    /// How deep widgets lie inside widgets, the top included. Each widget takes the entry of a
    /// list, the section of its kind and the list of its children, so a tree's levels beside its
    /// top and the page's list hold this many.
    static constexpr uint8_t DEPTH = (YamlTree::LEVELS - 2) / 3;

    /// Fills @p layout from the tree of a file, in place of what it held.
    ///
    /// A key a kind does not take, a value outside its range or choices, a font or a color the
    /// host lacks, a host's kind or key in a game's slide, a widget past the layout's room and a
    /// text past its room for text each go to @p report with their line and column. The rest of
    /// the file reads.
    ///
    /// With a contract, a widget it names that the file lacks, an action no on_press names and an
    /// on_press that names none of its actions are mistakes as well. So are a widget the view
    /// builds a file inside that names none with content, a content on any other widget and a
    /// content that names a file the view cannot fill there.
    ///
    /// @param tree      The file's tree, which the reader needs only during the call.
    /// @param file      The file's name for the report.
    /// @param format    What the file holds.
    /// @param report    Takes every mistake found.
    /// A control that a template builds, such as a strip of players, takes the template's widgets
    /// into @p layout in its place, its own keys over the template's top widget. A template it
    /// names that @p templates lacks is a mistake. A template holds one widget at its top, and
    /// neither a template's control, an animation nor a transition.
    ///
    /// @param contract   What the view of a host's layout needs of it, nullptr for nothing.
    /// @param templates  The templates a control takes its widgets from, nullptr for none.
    /// @return           False where the file holds a mistake.
    static bool read(const YamlTree& tree, const char* file, Format format, SlideLayout& layout,
                     FileReport& report, const Contract* contract = nullptr,
                     Templates* templates = nullptr);

    /// Gets the name of a state a widget's states may give a look, nullptr past the last.
    static const char* stateName(size_t i);

    /// Gets whether a layout holds every widget a contract names, each widget the view builds a
    /// file inside naming a file that fits it.
    static bool meets(const SlideLayout& layout, const Contract& contract);

    /// Gets the content a contract gives a widget.
    ///
    /// @return  nullptr where the view builds no file inside @p widget.
    static const Content* contentOf(const Contract& contract, const char* widget);

    /// Gets the place of an action's name among a view's names.
    ///
    /// @param actions  The names, nullptr for an action without one.
    /// @return         @p count where no action has @p name.
    static uint8_t actionOf(const char* const* actions, uint8_t count, const char* name);

    /// Gets the kinds of widget.
    static const Kind* kinds(size_t& count);

    /// Gets the keys every widget takes.
    static const Key* commonKeys(size_t& count);

    /// Gets the keys of an animation.
    static const Key* animationKeys(size_t& count);

    /// Gets the names of the palette's colors, which COLOR takes.
    static const char* colorName(size_t i);

    /// Gets the color of the palette at a place in the order of colorName(), as 0xRRGGBB.
    ///
    /// @return  0 past the last color.
    static uint32_t colorRgb(size_t i);

    /// Gets the names of the host's fonts, which FONT takes.
    static const char* fontName(size_t i);

    /// Gets a size a font comes in, which FONT_SIZE takes.
    ///
    /// @param font  The font's place in the order of fontName().
    /// @param i     The size's place, from the smallest up.
    /// @return      The size in pixels, 0 past the last.
    static uint8_t fontSize(size_t font, size_t i);

    /// Gets the place in the order of fontName() of the font a widget takes without one.
    static size_t standardFont();
};

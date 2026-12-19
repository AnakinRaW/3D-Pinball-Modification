// The host's views in the Arcade, each filled with made-up data as host-screens.md shows it. A
// press on a control notes its action and leads to the scene the host would show next, so the views
// work as a click-through of the host. Back returns to the scene a page was opened from.
#pragma once
#include "components/screen.h"
#include "components/slide.h"
#include <lvgl.h>
#include <stddef.h>
#include <stdint.h>

/// A scene of the gallery: its key, which the Arcade asks for, and its name in the Arcade.
struct GalleryScene {
    const char* key;
    const char* label;
    const char* group;   // the part of the host the scene belongs to, such as "service"
};

/// Notes a press on a control: the action's name and its value.
using GalleryNote = void (*)(const char* name, int32_t value);

/// Leads to another scene once the current event is done.
using GalleryGo = void (*)(const char* key);

/// Plays a game's preview in a viewport, as the host plays video/preview.rgb of the game's
/// directory.
using GalleryPreview = void (*)(lv_obj_t* viewport, const char* game);

/// Opens the host's menu over a scene of a running game.
///
/// @return  The objects of the menu built from its layout file.
using GalleryMenu = const Slide* (*)();

/// Takes the screen the gallery's games run on and the functions the gallery notes presses, leads
/// to scenes, plays previews and opens the host's menu with.
void galleryBegin(Screen& screen, GalleryNote note, GalleryGo go, GalleryPreview preview,
                  GalleryMenu menu);

/// Gets the gallery's scenes in the order of host-screens.md, then the built-in game's slide.
const GalleryScene* galleryScenes(size_t& count);

/// Builds the scene of @p key into @p parent, a full-screen object on the host's layer.
///
/// @param picked  True for a scene picked in the Arcade, which starts the way back afresh. False
///                for a scene a press led to, which Back returns from.
/// @return        The scene's key as the table holds it, nullptr for a key no scene has.
const char* galleryBuild(const char* key, lv_obj_t* parent, bool picked);

/// Leads to a scene from the scene shown, which Back then returns to, as the host's menu opens its
/// pages.
void galleryOpen(const char* key);

/// Gets whether a scene stands over a running game, where the swipe opens the host's menu.
bool galleryInGame(const char* key);

/// An object a view built from its layout file, with the place of its widget in the layout.
struct GalleryObject {
    uint16_t index;
    lv_obj_t* object;
};

/// Gets every object the view the scene shown built from a layout file, in the order of the build.
///
/// A widget built once for each item of a list gives an object for every item.
///
/// @param layout  The file's name, such as "notice-view".
/// @param count   Takes the number of objects.
/// @return        nullptr where the scene shows no view of that file.
const GalleryObject* galleryObjects(const char* layout, size_t& count);

/// Plays a transition on the view the scene shown built from a layout file, such as the curtain's
/// open on the closed curtain.
///
/// @param layout      The file's name, such as "curtain-view".
/// @param transition  The transition's name, such as "open".
/// @return            False where the scene shows no view of that file.
bool galleryPlay(const char* layout, const char* transition);

/// Stops what the scene shown runs, such as a countdown, before its objects go.
void galleryLeave();

/// A value a slide's label shows in braces: a number, or a text where @p text is not nullptr.
struct GalleryValue {
    const char* name;
    const char* text;
    int32_t number;
};

/// Sets the slide of a game outside the firmware that the scene game-slide shows, and the values
/// its labels show in braces.
///
/// The scene shows the layout the slide files give for @p layout, which the loader read from the
/// game's folder, and shows nothing where they give none. A name without a value shows nothing in
/// its label.
///
/// @param layout  The game's id and the slide's name, such as "comet-run/jackpot".
/// @param values  The values, which the gallery copies.
void gallerySlide(const char* layout, const GalleryValue* values, size_t count);

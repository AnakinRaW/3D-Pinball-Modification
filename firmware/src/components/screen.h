// Runs LVGL, the library for user interfaces, on the display. A game places LVGL's objects, such as
// labels, images and buttons, on the slides of its modes, on its overlay in front of them and on
// its background, and LVGL draws the parts of the screen that changed into one of two buffers while
// the display driver sends the other. The slide of the mode with the highest priority shows. The
// host's objects lie in front of everything the game shows. A touch on a control goes to that
// control. Any other touch reaches the game as a tap or a hold. The two flipper buttons move the
// focus between the controls and press the focused one, and reach the game where no control takes
// them. The game's pictures load from the
// card into the picture memory in the PSRAM without the game waiting for the card.
//
// Design: docs/firmware/components/screen.md.
#pragma once
#include "components/flipper-focus.h"
#include "components/picture-memory.h"
#include "core/priority-list.h"
#include "drivers/display.h"
#include "drivers/storage-service.h"
#include "game/component.h"
#include "game/layer.h"
#include <lvgl.h>

class Screen;

/// A picture file in the screen's picture memory, shown in as many LVGL images as the game likes.
///
/// A picture file is in LVGL's image format: a header of 12 bytes, then the pixels. The pixels are
/// RGB565 high byte first, or RGB565 low byte first followed by an opacity byte for each pixel.
class Picture {
public:
    /// Creates a picture of a screen that holds no file yet.
    explicit Picture(Screen& screen) : screen(screen) {}

    Picture(const Picture&) = delete;
    Picture& operator=(const Picture&) = delete;

    /// Reserves memory for a picture file, starts reading the file into it and returns at once.
    ///
    /// It releases the picture it held first. A load while the picture still loads starts once
    /// that read has landed.
    ///
    /// @param file  The picture file, such as one the file system opened in the game's directory.
    /// @note        The main loop calls it, after the screen's begin().
    void load(const FileReader& file);

    /// Creates an image of the picture inside @p parent, to place like any LVGL object.
    ///
    /// The image is empty until the picture has loaded and shows it from then on. The image of a
    /// picture that holds no opacity covers what lies behind it. Where that picture leaves the
    /// image empty, the image is black. The picture keeps its images in a list through their LVGL
    /// user data, which the game leaves alone.
    ///
    /// @param parent  The LVGL object the image lies in.
    /// @return        The image.
    lv_obj_t* show(lv_obj_t* parent);

    /// Deletes every image of the picture and frees its memory.
    ///
    /// A picture that still loads frees its memory once the read has landed.
    void release();

    /// Gets whether the picture still loads.
    bool loading() const;

    /// Gets whether the last load found no file, a short file, a file in no format the screen
    /// shows, or a full picture memory.
    bool failed() const { return failedLoad; }

private:
    friend class Screen;

    /// Where a load stands.
    enum class Step : uint8_t { IDLE, HEADER, PIXELS, LOADED };

    static constexpr size_t HEADER_BYTES = 12;   // LVGL's image header

    /// Takes an image the game deleted off the picture's list.
    static void forget(lv_event_t* e);

    /// Goes on with a load once its read has landed.
    ///
    /// @note  The screen's render() calls it in every pass.
    void settle();

    /// Starts reading the header of the file the picture loads next.
    void start();

    /// Sets the pixels into every image of the picture.
    void fill();

    Screen& screen;
    FileReader file;   // the file being loaded
    FileReader next;   // the file a load() during a read asked for
    FileRequest read;
    uint8_t header[HEADER_BYTES] = {};
    lv_image_dsc_t image = {};    // what every image of the picture shows once it has loaded
    uint8_t* room = nullptr;      // the header and the pixels in the picture memory
    size_t fileBytes = 0;         // the header and the pixels the file holds
    lv_obj_t* images = nullptr;   // the first image; each image's user data points at the next
    Step step = Step::IDLE;
    bool failedLoad = false;
    bool released = false;      // release() came while a read was on its way
    bool queued = false;        // load() came while a read was on its way, with next
    bool known = false;         // the picture stands in the screen's list
    Picture* later = nullptr;   // the next picture in the screen's list
};

/// LVGL on the display: the host's layer in front of the game's overlay, which lies in front of the
/// slides of the game's modes and of its background.
class Screen : public Component {
public:
    static constexpr size_t SLIDES = 8;        // one for each mode the mode stack runs at once
    static constexpr size_t ANIMATIONS = 32;   // the animations animate() follows at once
    static constexpr uint32_t TAP_MS = 500;    // display model: t_tap, the longest tap
    static constexpr uint16_t EDGE_PX = 24;   // display model: n_edge, the host's swipe starts here

    /// Creates the screen on a display driver.
    explicit Screen(Display& display) : display(display) {}

    Screen(const Screen&) = delete;
    Screen& operator=(const Screen&) = delete;

    /// Starts LVGL on the display driver and takes the free PSRAM as the picture memory.
    ///
    /// A second call does nothing.
    ///
    /// @note  The main task calls it at the start, after the display's begin().
    void begin();

    /// Runs LVGL: its timers, the handlers of its controls and the redraw.
    ///
    /// It goes on with every picture that loads first. LVGL rests while the display restarts.
    ///
    /// @note  The main loop calls it in every pass. It never waits for the display.
    void render();

    /// Takes a touch event and hands the touch to LVGL or makes a tap or a hold of it.
    ///
    /// A touch that comes down on a control goes to that control until the finger leaves the
    /// screen, and LVGL calls the control's handlers. A touch that comes down beside every control
    /// stays out of LVGL. It becomes SCREEN_TAPPED when it leaves the screen within TAP_MS and
    /// within Touch::SLOP_PX of where it came down. It becomes SCREEN_HELD on TOUCH_HELD.
    ///
    /// A touch that comes down in the right EDGE_PX beside every object of the host's layer, or on
    /// one that leaves the edge to the swipe, waits until it shows what it is. Moved Touch::SLOP_PX
    /// or more to the left, it is the host's swipe, which reaches neither LVGL nor the game.
    /// Otherwise it goes on as a touch anywhere else.
    ///
    /// A flipper button's press and its release go to the controls as FlipperFocus::press() hands
    /// them on, and reach the game as FLIPPER_PRESSED and FLIPPER_RELEASED where no control takes
    /// them.
    ///
    /// @return  True for every touch event and every flipper button's event, false for any other.
    bool translate(const DriverEvent& in, PinballEvents& out) override;

    /// Moves the focus for a flipper button held down, as FlipperFocus::update() does.
    ///
    /// @return  False, since it makes no pinball event.
    bool update(uint32_t now, PinballEvents& out) override;

    /// Lets the flipper buttons work the game's controls while the game waits for a choice.
    ///
    /// A switch of games ends the wait.
    ///
    /// @note  The main loop calls it, after begin().
    void choosing(bool waiting) { focus.choosing(waiting); }

    /// Gets the game's overlay, the parent of what lies in front of every slide.
    lv_obj_t* overlay() { return over; }

    /// Shows or hides the game's overlay.
    ///
    /// The hidden overlay keeps its objects. A change to them shows once the overlay shows again.
    ///
    /// @note  The main loop calls it, after begin().
    void showOverlay(bool shown);

    /// Gets the subject that tells LVGL objects of a change in the firmware's warnings.
    ///
    /// Its value is warningList's version() as render() saw it last. render() sets it when the
    /// version has changed, and LVGL then calls every observer of the subject. An observer reads
    /// the entries from warningList.
    ///
    /// @note  Valid from begin() on. The main task only.
    lv_subject_t* warnings() { return warningSubject; }

    /// Gets the game's background, the parent of what lies behind every slide.
    lv_obj_t* background() { return back; }

    /// Gets the slide of a mode, the parent of its objects.
    ///
    /// A second call for the same mode gets the same slide. A new slide lies at the mode's
    /// priority, above the slides of equal priority. Only the slide on top shows.
    ///
    /// @param layer  The mode's key and priority.
    /// @return       The slide, nullptr when SLIDES modes hold one already.
    lv_obj_t* slide(Layer layer);

    /// Keeps the slide of a mode hidden while its objects are being built, or lets it show.
    ///
    /// A held slide neither shows nor takes a touch, and the slide below it shows in its place.
    /// Letting it go shows it where it lies on top.
    ///
    /// @param layer  The mode's key and priority. A mode without a slide is left alone.
    /// @param held   True to keep the slide hidden, false to let it show.
    void hold(Layer layer, bool held);

    /// Deletes the slide of a mode with its objects, so the slide below shows.
    ///
    /// @param layer  The mode's key and priority. A mode without a slide is left alone.
    void remove(Layer layer);

    /// Starts an LVGL animation that stands still while its object's slide is covered.
    ///
    /// The animation pauses when another slide shows in place of its slide and goes on where it
    /// stood once its slide shows again. One started on a covered slide waits until its slide
    /// shows. An animation of an object on no slide runs as LVGL runs it.
    ///
    /// @param anim  The animation, set up as for LVGL's lv_anim_start(). Its variable is an LVGL
    ///              object. A function it names for its deletion still runs.
    /// @return      The running animation, nullptr when LVGL refused it or ANIMATIONS are followed
    ///              already.
    lv_anim_t* animate(const lv_anim_t& anim);

private:
    friend class ScreenAccess;
    friend class Picture;
    friend class VideoPlayer;

    /// One mode's slide: a full-screen object in the deck, under the mode's key.
    struct Slide {
        uint8_t key = 0;
        uint8_t priority = 0;
        lv_obj_t* box = nullptr;
        bool held = false;   // hold() keeps the slide hidden while it is built
        friend uint8_t priorityOf(const Slide& s) { return s.priority; }
    };

    /// What a touch beside every control became.
    enum class Gesture : uint8_t { NONE, TAP, HOLD };

    /// Where a touch at the right edge stands: a finger on the edge, a finger swiping, or the
    /// swipe let go.
    enum class Edge : uint8_t { NONE, TOUCHED, SWIPING, LET_GO };

    /// Gets whether the picture memory is empty, with every read of a picture or a frame landed.
    bool settled() const { return pictures.empty(); }

    /// Deletes the game's slides and the objects on its overlay and its background, releases its
    /// pictures and shows the overlay.
    void reset();

    /// Gets the last tap or hold once.
    ///
    /// @param at  Where the finger came down, set for a tap or a hold.
    /// @return    The gesture, NONE when there was none since the last call.
    Gesture takeGesture(TouchPoint& at);

    /// Gets where a touch at the right edge stands, for the host's edge hint and its menu.
    ///
    /// TOUCHED lasts while the finger rests on the edge and has not shown what it is. SWIPING lasts
    /// while the swipe moves. LET_GO comes once after the swipe's finger left the screen, and NONE
    /// follows it.
    ///
    /// @param x  The finger's x, set for TOUCHED and SWIPING. For LET_GO it is where the finger
    ///           left the screen.
    Edge edge(uint16_t& x);

    /// Lets the host's swipe start at the right edge over @p obj, an object of the host's layer
    /// that otherwise keeps every touch.
    static void leaveEdge(lv_obj_t* obj);

    /// Gets the host's layer, the parent of the host's objects, in front of LVGL's popups and of
    /// everything the game shows.
    lv_obj_t* hostLayer() { return host; }

    /// Shows or hides the host's layer.
    ///
    /// The hidden layer keeps its objects, which take no touch meanwhile. A game switch leaves them
    /// in place.
    void showHost(bool shown);

    /// Sets the display up again and sends the whole screen once the display is back.
    ///
    /// LVGL rests until then. Before begin() it does nothing.
    ///
    /// @note  Returns at once. The main loop calls it once the display module has its power back.
    void restart();

    /// Gets the slide @p obj lies on, nullptr for an object on no slide.
    lv_obj_t* slideOf(lv_obj_t* obj) const;

    /// Gets whether @p obj lies on the host's layer.
    bool onHost(const lv_obj_t* obj) const;

    /// Gets whether the host's layer shows.
    bool hostShown() const { return host != nullptr && !lv_obj_is_hidden(host); }

    /// Gets the slide that shows, nullptr when there is none.
    lv_obj_t* top() const;

    /// Gets the key of the mode that holds a slide, 0 for no slide.
    uint8_t keyOf(const lv_obj_t* slide) const;

    /// Shows the slide on top that is not held and hides every other.
    void restack();

    /// Hands a part of the rendered screen to the display driver.
    static void flush(lv_display_t* d, const lv_area_t* area, uint8_t* pixels);

    /// Gives LVGL the finger of a touch handed to it.
    static void readTouch(lv_indev_t* indev, lv_indev_data_t* data);

    /// Gets the control under a point, nullptr where there is none.
    lv_obj_t* controlAt(TouchPoint at) const;

    /// Points @p out at a tap or a hold and notes it for takeGesture().
    void makeGesture(Gesture g, uint32_t time, PinballEvents& out);

    /// Gets the object of the host's layer under a point that takes touches, nullptr where there
    /// is none.
    lv_obj_t* hostAt(TouchPoint at) const;

    /// Gets whether a touch at the right edge may become the host's swipe, which it may where no
    /// object of the host's layer keeps it.
    bool edgeFree(TouchPoint at) const;

    /// Hands LVGL the finger at a point.
    void press(TouchPoint at, bool down);

    /// Takes a touch event of a touch that came down at the right edge.
    void atEdge(const DriverEvent& in, TouchPoint at, PinballEvents& out);

    /// Takes an animation off the list once LVGL deletes it, and runs the game's function for it.
    static void forgetAnimation(lv_anim_t* a);

    /// Pauses every animation on a covered slide and lets those on the slide that shows go on.
    void pauseCovered();

    /// An animation animate() started, with the function its starter named for its deletion.
    struct Animation {
        lv_anim_t* running = nullptr;
        lv_anim_deleted_cb_t deleted = nullptr;
        bool paused = false;   // the screen paused it, so the screen resumes it
    };

    Display& display;
    PictureMemory pictures;
    Picture* first = nullptr;   // every picture that has loaded once
    lv_display_t* lv = nullptr;
    lv_obj_t* back = nullptr;             // a full-screen object on LVGL's screen
    lv_obj_t* deck = nullptr;             // the same, created after back, so it lies in front of it
    lv_obj_t* over = nullptr;             // the same, created after deck, so it lies in front of it
    lv_obj_t* host = nullptr;             // a full-screen object on LVGL's system layer
    lv_indev_t* pointer = nullptr;        // LVGL's input of the touches handed to it
    PriorityList<Slide, SLIDES> slides;   // the game's slides, the one that shows first
    int32_t firstRow = 0;   // the rows that changed in this refresh, from firstRow to lastRow
    int32_t lastRow = -1;
    Animation animations[ANIMATIONS];
    TouchPoint finger = {};            // where the finger of the touch handed to LVGL is
    bool pressed = false;              // LVGL sees that finger on the screen
    bool handed = false;               // the last touch went to LVGL, set at its TOUCH_DOWN
    TouchPoint downAt = {};            // where the touch beside every control came down
    uint32_t downUs = 0;               // nowUs() when it came down
    bool strayed = false;              // it moved Touch::SLOP_PX or more from where it came down
    bool held = false;                 // it became a hold
    PinballEvent gesture = {};         // the tap or hold that translate() points at
    PinballEvent flipper = {};         // the flipper button's event that translate() points at
    FlipperFocus focus;                // the flipper buttons' way to the controls
    bool onControl = false;            // the last touch came down on a control
    lv_obj_t* downControl = nullptr;   // the control the last touch came down on
    bool waiting = false;              // the touch at the right edge has not shown what it is yet
    Edge edgeNow = Edge::NONE;
    uint16_t edgeX = 0;
    Gesture lastGesture = Gesture::NONE;
    TouchPoint lastAt = {};
    bool begun = false;
    bool redraw = false;                      // the whole screen goes out once the display is back
    lv_subject_t* warningSubject = nullptr;   // LVGL's subject of the warnings
    uint32_t warningsSeen = 0;                // warningList's version() as render() saw it last
    static Screen* animating;                 // the screen whose animations LVGL reports deleted
};

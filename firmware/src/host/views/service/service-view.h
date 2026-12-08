// Draws Service with the operator's steps, the lights' adapter, the operator test, the firmware and
// the config.
//
// Design: docs/firmware/host-screens.md.
#pragma once
#include "components/controls.h"
#include "components/slide.h"
#include "host/views/view.h"

/// Service: the operator's steps, the adapter the lights run from, and the firmware and the config
/// below them. A change of the adapter asks first in a dialog that warns of an adapter too weak.
/// The layout comes from service-view.yml, the dialog from the file adapter_dialog names with
/// content.
class ServiceView : public View {
public:
    static constexpr uint8_t SMALL_ADAPTER_A = 3;   // lighting.md: the two adapter profiles
    static constexpr uint8_t LARGE_ADAPTER_A = 6;

    /// What the player can press. A press on the adapter's row opens the dialog, and ADAPTER
    /// comes with the adapter's new rating in amperes once the dialog confirmed it. ANSWER stays in
    /// the view: the dialog's buttons report it, with 1 for the change.
    enum Action : uint8_t { BACK, RECORD, CALIBRATE, ADAPTER, TEST, ANSWER };
    /// The names on_press takes for the actions, nullptr for an action no press reports.
    static constexpr const char* ACTIONS[] = {"back",    "record", "calibrate",
                                              "adapter", "test",   nullptr};
    /// The widgets the view needs in its layout file.
    static constexpr const char* WIDGETS[] = {"back", "record",   "calibrate", "adapter",
                                              "test", "firmware", "config"};
    /// The widgets the view needs in the layout file of the adapter's dialog.
    /// The widget the adapter's dialog opens in, which names the dialog's file with content.
    static constexpr const char* DIALOG_PLACE = "adapter_dialog";
    static constexpr const char* DIALOG_WIDGETS[] = {"backdrop", "dialog", "text", "left", "right"};

    /// What the page names.
    struct About {
        const char* firmware = "";            // the firmware's build, such as its commit
        const char* config = "";              // the config file and its state
        uint8_t adapterA = SMALL_ADAPTER_A;   // the adapter the config names, in amperes
    };

    void build(lv_obj_t* parent, const About& about, Pressed pressed, void* context);

    /// Gets the adapter's rating the page shows, in amperes.
    uint8_t adapter() const { return adapterA; }

    /// Gets the objects of the last build, one for each widget of service-view.yml.
    ///
    /// @note The objects stay valid while the parent of the last build stands.
    const Slide& built() const { return slide; }

    /// Gets the objects of the dialog that asks to change the adapter, one for each widget of
    /// the dialog's file.
    ///
    /// @note The objects stay valid while the dialog shows.
    const Slide& asked() const { return dialogSlide; }

    /// Opens the dialog on a press of the adapter's row and answers it, and reports every other
    /// press.
    void pressed(uint8_t action, int32_t value) override;

private:
    static constexpr size_t SHORT_CHARS = 24;       // a dialog's title or a button's text
    static constexpr size_t ABOUT_CHARS = 64;       // the line of the firmware or the config
    static constexpr size_t QUESTION_CHARS = 128;   // the dialog's question

    /// Fills the dialog that asks to change the adapter to the other rating.
    class Question final : public SlideContext {
    public:
        /// Writes the dialog's texts.
        ///
        /// @param toLarger  True asks to change to the larger adapter.
        explicit Question(bool toLarger);

        void adjust(SlideWidget& w, uint16_t item) override;

    private:
        bool larger = false;
        char title[SHORT_CHARS] = {};
        char text[QUESTION_CHARS] = {};
        char small[SHORT_CHARS] = {};   // the left button, at the smaller adapter
        char large[SHORT_CHARS] = {};   // the right button, at the larger adapter
    };

    /// Fills the lines of the firmware and the config.
    void adjust(SlideWidget& w, uint16_t item) override;

    /// Opens the dialog that asks to change the adapter to the other rating.
    void ask();

    /// Closes the dialog, and with @p change sets the other rating and reports it.
    void answer(bool change);

    /// Shows the adapter's rating in its row.
    void showAdapter();

    Slide slide;
    Slide dialogSlide;
    const char* firmware = "";   // read while build() builds
    const char* config = "";
    uint8_t adapterA = SMALL_ADAPTER_A;
    lv_obj_t* adapterRow = nullptr;
    lv_obj_t* dialog = nullptr;
};

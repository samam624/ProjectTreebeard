// The touch timing rules and what the current contact is doing. Touch and panel share one SPI bus, so anything that
// draws or writes flash reads this to stay out of the way of a touch reading.
#pragma once

#if TREEBEARD_ENABLE_DISPLAY
// How often handleTouchInput() samples T_IRQ. Was 32 ms while every poll was a touched() SPI
// transaction; since the 2026-08-30 IRQ-primary redesign a poll is a free GPIO read and SPI reads
// have their own spacing (TOUCH_POST_SPI_BLACKOUT_MS, TOUCH_CONFIRM_SETTLE_MS). 2026-12-12 review,
// host-run handleTouchInput(): at 32 ms the confirming read needed two consecutive LOW polls, so a
// 50 ms tap starting 1 ms after a poll got zero reads and was dropped. At 8 ms a contact is seen
// within 8 ms and read once it has settled.
const uint32_t TOUCH_POLL_INTERVAL_MS = 8;
// T_IRQ must have been LOW this long before the gesture's one coordinate read, so the read is
// not taken on the raw first-contact edge. Was implicitly one 32 ms poll (up to 64 ms).
const uint32_t TOUCH_CONFIRM_SETTLE_MS = 16;
// 2026-08-30 gesture redesign: open the receiver brightness controls with a long-press
// (hold, no lift) anywhere on the dashboard, replacing the old double-tap-anywhere gesture.
// The double-tap version required this resistive panel to reliably tell "two clean release
// events" apart from ordinary contact bounce, which it did not do well in practice (field
// report: it mostly just registered as a single tap on whatever plant card it landed on).
// A long-press only needs "is a contact still present", which this hardware handles far
// more reliably - no second-touch coordination, no bounce-as-second-tap risk. This also
// lets a genuine short tap on a plant card act immediately (see handleTouchInput()) instead
// of every tap being deferred for up to 650ms (the old double-tap window) to see if a second
// one followed - that mandatory wait, with no tap-feedback on screen, was the leading suspect
// for taps "freezing" rather than opening a card's diagnostic view.
const uint32_t TOUCH_LONG_PRESS_MS = 550;
// 2026-08-30, same-day follow-up: a raw touch-up sample is not immediately trusted as a real
// release - handleTouchInput() requires it to hold for this long first. Removing the old
// double-tap design's 650ms deferral (above) made ordinary taps instant, but that deferral
// had also been absorbing resistive-panel contact bounce as a side effect the whole time -
// this codebase's own prior comment on the removed TOUCH_DOUBLE_TAP_MIN_GAP_MS said bounce on
// this exact panel can span up to ~120ms between release events. Without an equivalent
// safeguard, a single physical tap could fire the tap/collapse action 2-3 times in rapid
// succession, corrupting the expand/collapse sequence (confirmed field symptom: a card stuck
// half-drawn, or a tap silently toggling back to its prior state). 160ms = the ~120ms bounce
// ceiling plus one TOUCH_POLL_INTERVAL_MS (32ms) of polling-phase margin, rounded up - still
// far below the old 650ms, so a genuine tap still feels immediate.
// 2026-12-12: this now only RE-ARMS the panel. The tap itself acts on the press.
const uint32_t TOUCH_RELEASE_STABLE_MS = 160;
// T_IRQ high for this long breaks a hold: contact that returns later is timed as a new hold, so
// bounce at the end of a slow tap can't open the brightness window. A shorter flicker is ignored, so
// one bad sample can't cost a real hold its timing. Contact that returns before
// TOUCH_RELEASE_STABLE_MS of quiet still belongs to the same gesture and can't tap again.
const uint32_t TOUCH_HOLD_BREAK_MS = 24;
// 2026-08-30 IRQ-primary redesign, phone-a-friend consultation "display-touch-corruption-
// 2026-08-30": confirmed by isolation test (touch SPI fully disabled -> zero card-art
// corruption over an extended watch) that touch SPI transactions during active gestures, not
// idle polling, are the actual corruption trigger. The gesture logic above (long-press hold +
// release-stability) was correct in shape but implemented by re-calling touchScreen.touched()
// every TOUCH_POLL_INTERVAL_MS the whole time a finger was down or just lifted - a plain tap
// cost 5-20+ SPI transactions clustered right around the TFT writes that follow. handleTouchInput
// now treats the T_IRQ GPIO level (free, no SPI) as the primary down/up signal and only spends a
// real SPI transaction (touchScreen.getPoint()) when coordinates are actually needed: once per
// gesture at the confirmed initial press, and repeatedly only while actively dragging the
// brightness slider. This constant is the settle window enforced after every such SPI read,
// on both the down and release side, before trusting the T_IRQ level again - XPT2046's PENIRQ
// can glitch/deassert during and immediately after a conversion (this is documented ADC
// behavior, not a hardware fault), so a release must never be evaluated from a GPIO sample
// taken inside this window. Value = the original 32 ms poll interval; kept at 32 ms when the
// poll went to 8 ms (2026-12-12), since this is the bus guard, not a polling artifact.
const uint32_t TOUCH_POST_SPI_BLACKOUT_MS = 32;
const int TOUCH_TARGET_MARGIN = 48;
#endif

bool brightnessOverlayOpen = false;
bool touchWasDown = false;
bool touchWakeOnlyThisGesture = false;
int16_t lastTouchX = -1;
int16_t lastTouchY = -1;
uint32_t lastTouchPollMs = 0;
// 2026-08-30 gesture redesign - see TOUCH_LONG_PRESS_MS's own comment. touchDownStartMs marks
// when the CURRENT contact began (reset on every new touch-down); longPressFired latches once
// the long-press action has fired for this contact, so it can't also fire the ordinary tap
// action on release, and can't fire more than once while still held.
uint32_t touchDownStartMs = 0;
bool longPressFired = false;
// 2026-08-30, same-day follow-up: a raw "not touched" sample on release is not trusted until
// it holds for TOUCH_RELEASE_STABLE_MS - see that constant's own comment for why (contact
// bounce on this resistive panel can otherwise fire the tap/collapse action 2-3 times for one
// physical press once the old 650ms deferral, which absorbed this for free, was removed).
uint32_t releaseCandidateSinceMs = 0;
bool releaseCandidatePending = false;
// 2026-08-30 IRQ-primary redesign - see TOUCH_POST_SPI_BLACKOUT_MS's comment. touchPendingConfirm
// is true for the single poll between "T_IRQ just read LOW" and "spent this gesture's one SPI
// read" - lets touchDownStartMs (above) start ticking from the very first LOW sample while still
// deferring the actual touchScreen.getPoint() call by one poll interval, so it isn't taken on a
// poorly-settled first-contact sample. lastTouchSpiMs is the timestamp of the most recent real
// SPI transaction (initial press or a drag sample) - both the down and release sides of
// handleTouchInput() check against it before trusting a fresh T_IRQ read.
bool touchPendingConfirm = false;
uint32_t lastTouchSpiMs = 0;
// 2026-08-30 bidirectional bus-turnaround guard, phone-a-friend consultation
// "display-touch-corruption-2026-08-30": the IRQ-primary redesign above cut a plain tap to
// exactly one touch SPI transaction, which reduced (but per the user's field report, did not
// eliminate - roughly 1/10 taps) the card-art corruption. TOUCH_POST_SPI_BLACKOUT_MS only ever
// protected touch's own recent SPI activity; it said nothing about how recently the DISPLAY side
// had written something, and drawPlantSpriteComposited()/renderDashboardDataOnly() keep writing
// on their own independent cadence regardless of touch state. touchAcquisitionPending, set the
// moment T_IRQ first reads LOW, tells loop() to skip its three periodic display-writing calls
// (renderDashboardDataOnly/renderAnimatedPlantArt/renderUi) so the gesture's one unavoidable
// coordinate read never lands immediately adjacent to an unrelated TFT burst - see
// handleTouchInput()'s use of it and loop()'s three gated call sites. lastDisplaySpiActivityMs is
// stamped by loop() right after each of those calls runs, so handleTouchInput() can require
// quiet on both sides (not just its own) before spending the read.
//
// 2026-08-31 follow-up, phone-a-friend consultation "treebeard-slider-fix-20260831": the
// brightness slider was still visibly glitchy in the field after the above. The paragraph
// this replaces was half right - loop() DOES skip all three periodic writers unconditionally
// while brightnessOverlayOpen is true, so no THIRD-PARTY display traffic can land next to a
// slider's touch read (see loop()'s own `if (brightnessOverlayOpen) { ...; return; }` gate).
// But it wrongly concluded from that alone that the drag path didn't need its own turnaround
// guard - every slider sample (the first one, embedded in the press-classification block, and
// every drag-continuation sample after it) called previewTouchBrightness() to paint the new
// knob position in the SAME poll as the touch SPI read that produced it, with no gap at all.
// Since TOUCH_POST_SPI_BLACKOUT_MS == TOUCH_POLL_INTERVAL_MS, that read-then-immediate-write
// adjacency repeated on every single poll for as long as a finger was moving on the slider -
// the exact adjacency condition already proven to corrupt the display for taps, just recurring
// dozens of times per drag instead of once per tap. The fix (sliderPaintPending) split the read
// and its paint across two separate polls so they were never adjacent. 2026-12-11: the slider
// and that state were removed; brightness now steps with - / + buttons, a plain tap gesture.
volatile bool touchAcquisitionPending = false;
volatile uint32_t lastDisplaySpiActivityMs = 0;
// Set true the instant a long-press opens the overlay, for the rest of that held contact. Reset
// on the next fresh touch-down. (Until 2026-12-11 it also kept that contact from being read as a
// slider drag; the slider is gone.)
bool overlayOpenedThisGesture = false;
// 2026-08-30 latched-target fix, phone-a-friend consultation "display-touch-corruption-
// 2026-08-30": field-reported twice - rapid-mashing the brightness "-" button could close the
// overlay instead of decrementing. Root cause (per that consultation): TOUCH_RELEASE_STABLE_MS
// merges any re-press arriving within 160ms of a lift into the SAME ongoing gesture (needed to
// absorb this panel's own documented ~120ms release bounce - see that constant's comment), so
// mashing faster than that never actually completes a release until the user stops entirely.
// While merged, the old code kept re-sampling touch coordinates every poll and overwriting
// lastTouchX/lastTouchY unconditionally (even while sitting on a button, not dragging) - normal
// touch jitter across many rapid re-samples could drift that cached position outside the
// minus button's hitbox (only 4px inset from the modal's own left edge) by the time the merged
// gesture finally released, misfiring the release handler's outside-tap-closes catch-all.
// overlayTouchTarget is classified exactly ONCE, from the gesture's single confirmed press
// coordinate (see touchPendingConfirm's use of it), and never reclassified from a later,
// possibly-drifted sample - the release handler dispatches on this latched target instead of
// re-deriving one from lastTouchX/lastTouchY.
enum class OverlayTouchTarget : uint8_t { None, Minus, Plus, Screen, Sound, Flip, Close };
OverlayTouchTarget overlayTouchTarget = OverlayTouchTarget::None;
// 2026-12-12: every press acts at the confirmed contact, not after the release debounce (- and +
// first, then the rest of the window, then plant cards as the maintainer felt the difference). - and +
// change the backlight in the same poll as the coordinate read. Everything that paints waits here
// until TOUCH_POST_SPI_BLACKOUT_MS after that read, so the read and the TFT write are never
// adjacent. The release then only re-arms.
bool pressActionPending = false;
// This contact started on the open brightness window, so its press was its whole action: it can't
// also long-press, or tap the card underneath after Close.
bool pressHandledThisGesture = false;
// The card that was open (-1 = none) when this contact began. A card opens or closes on the press,
// before a hold can be told from a tap, so a hold that registers puts this back first.
int8_t expandedCardSlotAtPress = -1;
// 2026-12-11 review: XPT2046_Touchscreen 1.4 returns pressure 0 for a contact too light to measure
// but keeps the LAST valid X/Y, so an unchecked light tap on + could act at the previous tap's
// spot (the - button). A confirming read now needs pressure, and gets this many tries before the
// gesture is abandoned and ignored until the finger lifts, so a feather-light hold can no longer
// keep display writes deferred indefinitely.
const uint8_t TOUCH_CONFIRM_MAX_ATTEMPTS = 4;
uint8_t touchConfirmAttempts = 0;
bool touchIgnoreUntilRelease = false;
// 2026-08-30 ISOLATION TEST, phone-a-friend consultation "display-touch-corruption-2026-08-30":
// DisplayCenter/docs/DISPLAY_ANIMATION_ART_CORRUPTION_2026-08-12.md's "Not yet tried" section
// flagged this as the highest-value untried diagnostic and it was never actually run before two
// more rounds of gesture-timing fixes (which only changed touch SPI traffic volume, not whether
// touch SPI traffic is the actual trigger). When true, handleTouchInput() returns before ever
// calling touchScreen.touched()/getPoint() - zero XPT2046 SPI transactions during a touch
// gesture, not just idle-suppressed ones. Taps/holds do nothing while this is true; that is the
// point of the test. touchSpiTransactionCount (exposed on /device) must stay at 0 for the whole
// test run - if it doesn't, something outside handleTouchInput() is also calling the touch
// driver and the isolation is not clean. Revert to false once the test is complete either way.
// RESULT (2026-08-30): isolation test confirmed - zero touch SPI traffic, zero card-art
// corruption over an extended watch. Flipped back to false now that handleTouchInput() has
// been redesigned (see TOUCH_POST_SPI_BLACKOUT_MS) to minimize real touch SPI transactions
// instead of eliminating them outright.
const bool TOUCH_SPI_DIAGNOSTIC_DISABLE_ALL = false;
volatile uint32_t touchSpiTransactionCount = 0;
int8_t expandedCardSlot = -1; // artSlots[] index rendered as the tap-to-expand detail view, -1 = none

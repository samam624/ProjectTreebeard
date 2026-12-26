// Taps and holds: what is under the finger, and what it does. Acts on the press, not the release.
#pragma once

bool pointInside(int16_t x, int16_t y, int left, int top, int width, int height)
{
  return x >= left && x < left + width && y >= top && y < top + height;
}

// A tap, acted on at the press (see handleTouchInput(); a hold undoes it) - either closes the
// currently expanded detail card (tapping anywhere while one is open) or, if none is open,
// expands whichever plant card the tap landed on. Mirrors the brightness overlay's "no hidden
// control activates unless dashboardControlsAllowed" guard.
void handleDashboardSingleTap(int16_t x, int16_t y)
{
#if TREEBEARD_ENABLE_WIFI
  if (wifiSetupPortalActive || pendingRestartMs != 0)
  {
    return;
  }
#endif
  if (expandedCardSlot >= 0)
  {
    int8_t slotToCollapse = expandedCardSlot;
    expandedCardSlot = -1;
    collapsePlantCardInPlace(artSlots[slotToCollapse]);
    return;
  }
  for (uint8_t i = 0; i < artSlotCount; i++)
  {
    if (artSlots[i].enabled && pointInside(x, y, artSlots[i].x, artSlots[i].y, artSlots[i].w, artSlots[i].h))
    {
      expandedCardSlot = i;
      expandPlantCardInPlace(artSlots[i]);
      return;
    }
  }
}

// A hold took over from the press that opened or closed a card: put the cards back as they were.
// Painted now, not left to the window's close, because the cards show around the window's edges.
// The bounds check covers a layout change that arrived during the hold.
void restoreCardStateAtPress()
{
  if (expandedCardSlot == expandedCardSlotAtPress)
  {
    return;
  }
  if (expandedCardSlot >= 0)
  {
    const int8_t slotToCollapse = expandedCardSlot;
    expandedCardSlot = -1;
    collapsePlantCardInPlace(artSlots[slotToCollapse]);
  }
  if (expandedCardSlotAtPress >= 0 && expandedCardSlotAtPress < artSlotCount && artSlots[expandedCardSlotAtPress].enabled)
  {
    expandedCardSlot = expandedCardSlotAtPress;
    expandPlantCardInPlace(artSlots[expandedCardSlot]);
  }
}

// 2026-08-30 gesture redesign - see TOUCH_LONG_PRESS_MS's own comment for why long-press
// replaced double-tap-anywhere. Dashboard-wide, same reachability guard as the tap-to-expand
// path below; only opens the overlay (closing it is already handled entirely by the existing
// button/outside-tap release logic further down, unchanged).
void handleDashboardLongPress()
{
#if TREEBEARD_ENABLE_WIFI
  if (wifiSetupPortalActive || pendingRestartMs != 0)
  {
    return;
  }
#endif
  if (brightnessOverlayOpen)
  {
    return;
  }
  restoreCardStateAtPress();
  brightnessOverlayOpen = true;
  drawBrightnessOverlay();
}

// A press outside the brightness window, from handleTouchInput(), TOUCH_POST_SPI_BLACKOUT_MS after
// its read. Uses the gesture's one confirmed press coordinate.
void dispatchDashboardTap()
{
  if (brightnessOverlayOpen)
  {
    return;
  }
#if TREEBEARD_ENABLE_WIFI
  if (pendingRestartMs != 0)
  {
    return;
  }
  if (wifiSetupPortalActive)
  {
    // The setup screen's only control. A generous margin around the drawn button, since a
    // corner of a resistive panel inside an enclosure lip is not a precise place to tap.
    int flipX, flipY, flipW, flipH;
    setupFlipButtonRect(flipX, flipY, flipW, flipH);
    if (pointInside(lastTouchX, lastTouchY, flipX - 12, flipY - 12, flipW + 24, flipH + 20))
    {
      setDisplayFlippedLocal(!displayFlipped);
    }
    return;
  }
#endif
  handleDashboardSingleTap(lastTouchX, lastTouchY);
  lastDisplaySpiActivityMs = millis();
}

// The painting half of a brightness-window press, TOUCH_POST_SPI_BLACKOUT_MS after its read.
void dispatchOverlayTarget()
{
  uint8_t brightness;
  bool screenOn;
  portENTER_CRITICAL(&displaySettingsMux);
  brightness = displaySettings.brightnessPercent;
  screenOn = displaySettings.screenOn;
  portEXIT_CRITICAL(&displaySettingsMux);

  // Dispatch on the target LATCHED at this gesture's one confirmed press (see
  // overlayTouchTarget's own comment) - never re-derived from lastTouchX/lastTouchY here.
  // Re-deriving from the current (possibly-drifted, or merged-gesture-stale) coordinate was
  // the actual bug: a button-origin gesture could resolve here as "outside the panel" and
  // close the overlay instead of acting on the button the user was still on.
  switch (overlayTouchTarget)
  {
    case OverlayTouchTarget::Minus:
    case OverlayTouchTarget::Plus:
      // Already stepped at the press. Only the value and level bar changed - see
      // drawBrightnessLevelRow()'s comment.
      drawBrightnessLevelRow(brightness, screenOn);
      lastDisplaySpiActivityMs = millis();
      break;
    case OverlayTouchTarget::Screen:
    {
      bool newScreenOn = !screenOn;
      applyDisplaySettingsFromTouch(brightness, newScreenOn);
      if (!screenOn)
      {
        // Only this button's own color/label changed - see
        // drawBrightnessScreenButtonRow()'s comment.
        drawBrightnessScreenButtonRow(newScreenOn);
        lastDisplaySpiActivityMs = millis();
      }
      break;
    }
    case OverlayTouchTarget::Sound:
      // Only this button's own color/label changed - see drawBrightnessSoundButtonRow()'s
      // comment. Painted before the change is saved, so the flash write can't delay it.
      drawBrightnessSoundButtonRow(!soundEnabled);
      lastDisplaySpiActivityMs = millis();
      setSoundEnabledLocal(!soundEnabled);
      break;
    case OverlayTouchTarget::Flip:
      // Leaves the overlay open, repainted the new way up, so a wrong guess is one more tap
      // on the same button (which is now on the opposite physical side).
      setDisplayFlippedLocal(!displayFlipped);
      break;
    case OverlayTouchTarget::Close:
      brightnessOverlayOpen = false;
      // Not displayDirty=true - that would force a full renderUi() (re-read/parse ui.json,
      // fillScreen, redraw the header, rebuild every card) purely to erase this modal, which
      // is exactly the "whole display refreshes"/visible flash the surgical-redraw rule
      // exists to avoid. restoreCardsFromCache() gets the same visual result (every card's
      // real content is back, correctly) from PlantArtSlot's own cache alone - see its
      // comment. Also a genuinely large write burst, so tracked by lastDisplaySpiActivityMs
      // the same as loop()'s three periodic writers.
      restoreCardsFromCache();
      lastDisplaySpiActivityMs = millis();
      break;
    case OverlayTouchTarget::None:
    default:
      // Dead space inside the panel - a no-op.
      break;
  }
}

void handleTouchInput(uint32_t now)
{
  // 2026-12-12: loop()'s top-of-iteration `now` can predate a lastDisplaySpiActivityMs stamped
  // during server.handleClient(); (now - stamp) would then wrap to "long quiet" and let a touch
  // read land beside that write. A fresh clock can never be older than any stamp.
  now = millis();
  if (!touchReady || now - lastTouchPollMs < TOUCH_POLL_INTERVAL_MS)
  {
    return;
  }
  lastTouchPollMs = now;

  if (TOUCH_SPI_DIAGNOSTIC_DISABLE_ALL)
  {
    // See TOUCH_SPI_DIAGNOSTIC_DISABLE_ALL's comment - deliberately returns before the T_IRQ
    // read below is even reached, so this whole function is a no-op for the isolation test.
    return;
  }

  // T_IRQ is active-low and can be sampled without touching the shared SPI bus at all - see
  // TOUCH_POST_SPI_BLACKOUT_MS's comment for why this is now the primary down/up signal instead
  // of repeatedly calling touchScreen.touched()/getPoint() (each a real XPT2046 SPI transaction).
  const bool irqLow = digitalRead(TOUCH_IRQ) == LOW;
  const bool inPostSpiBlackout = now - lastTouchSpiMs < TOUCH_POST_SPI_BLACKOUT_MS;

  // Once the read that touchAcquisitionPending was deferring writes for has actually
  // happened (touchPendingConfirm cleared) and its own post-read guard has elapsed, resume
  // letting loop() write to the display again.
  if (touchAcquisitionPending && !touchPendingConfirm && !inPostSpiBlackout)
  {
    touchAcquisitionPending = false;
  }

  // A press waiting to act (see pressActionPending): carry it out once the read that produced it is
  // a full blackout window old. Nothing else this poll, so a new gesture's read can't follow
  // this write without its own display-quiet check seeing the fresh stamp.
  if (pressActionPending && !inPostSpiBlackout)
  {
    pressActionPending = false;
    if (brightnessOverlayOpen)
    {
      dispatchOverlayTarget();
    }
    else
    {
      dispatchDashboardTap();
    }
    return;
  }

  if (!touchWasDown && !touchPendingConfirm)
  {
    // Fully idle: watch T_IRQ only, zero SPI transactions.
    releaseCandidatePending = false;
    if (touchIgnoreUntilRelease)
    {
      if (!irqLow)
      {
        touchIgnoreUntilRelease = false;
      }
      return;
    }
    if (irqLow)
    {
      touchPendingConfirm = true;
      touchConfirmAttempts = 0;
      touchDownStartMs = now;
      // Start deferring loop()'s periodic display writes immediately - see
      // touchAcquisitionPending's comment. Better to hold off a card's animation tick for a
      // few ms than let it land right next to the coordinate read this gesture is about to need.
      touchAcquisitionPending = true;
    }
    return;
  }

  if (touchPendingConfirm)
  {
    if (!irqLow)
    {
      // Released/bounced before a confirmed sample was ever taken - noise, not a gesture.
      // touchAcquisitionPending is left for the check at the top of this function to clear: a
      // pressure-0 retry read may have run a moment ago, and clearing it here let loop()'s
      // writers run in the same iteration, right beside that read (2026-12-12 review).
      touchPendingConfirm = false;
      return;
    }

    if (now - touchDownStartMs < TOUCH_CONFIRM_SETTLE_MS)
    {
      return;
    }

    // Held LOW for TOUCH_CONFIRM_SETTLE_MS - ready to spend this gesture's one SPI read, but
    // only once BOTH sides of the bus have been quiet for a full blackout window. Guards
    // against touch's own recent activity (inPostSpiBlackout) as well as the display's -
    // loop() has been deferring its writes since touchAcquisitionPending went true above, so
    // this is really just waiting for whatever write was already in flight/scheduled before
    // this gesture started to have finished settling.
    if (inPostSpiBlackout || now - lastDisplaySpiActivityMs < TOUCH_POST_SPI_BLACKOUT_MS)
    {
      return;
    }

    // Both sides confirmed quiet - explicitly force both CS lines high before this
    // transaction so neither controller can still be mid-address-window from whatever it was
    // last doing, then take the one read on a settled sample rather than the raw first-contact
    // edge.
    digitalWrite(TFT_CS, HIGH);
    digitalWrite(TOUCH_CS, HIGH);
    touchSpiTransactionCount++;
    TS_Point point = touchScreen.getPoint();
    // Re-read the clock rather than reusing the pre-transaction `now` - getPoint() is a real
    // SPI transaction and stamping before it starts understates how recently touch was
    // actually active, the same class of gap already fixed for lastDisplaySpiActivityMs above.
    lastTouchSpiMs = millis();
    int16_t x = -1;
    int16_t y = -1;
    // point.z == 0 is the library's "too light to measure", with stale X/Y - see
    // TOUCH_CONFIRM_MAX_ATTEMPTS.
    if (point.z == 0 || !mapRawTouchToScreen(point.x, point.y, x, y))
    {
      // Bad sample while still genuinely held down (irqLow just confirmed it) - retry next
      // poll without resetting touchDownStartMs, so one noisy reading can't cost a real
      // long-press its timing. touchAcquisitionPending stays true so display writes remain
      // deferred for the retry, but only for a bounded number of tries.
      if (++touchConfirmAttempts >= TOUCH_CONFIRM_MAX_ATTEMPTS)
      {
        // touchAcquisitionPending stays set: this read was just taken, and the top of this
        // function clears it only after TOUCH_POST_SPI_BLACKOUT_MS. Clearing it here let loop()
        // write to the TFT in the same iteration as the read - the one path where a light press
        // bypassed the bus guard (2026-12-12 review, host test: writes permitted right after
        // read 4).
        touchPendingConfirm = false;
        touchIgnoreUntilRelease = true;
      }
      return;
    }

    touchPendingConfirm = false;
    touchWasDown = true;
    touchWakeOnlyThisGesture = false;
    longPressFired = false;
    overlayOpenedThisGesture = false;
    pressHandledThisGesture = false;
    pressActionPending = false;
    expandedCardSlotAtPress = expandedCardSlot;
    releaseCandidatePending = false;
    overlayTouchTarget = OverlayTouchTarget::None;
    lastTouchX = x;
    lastTouchY = y;

    bool screenOn;
    uint8_t brightness;
    portENTER_CRITICAL(&displaySettingsMux);
    screenOn = displaySettings.screenOn;
    brightness = displaySettings.brightnessPercent;
    portEXIT_CRITICAL(&displaySettingsMux);
    if (!screenOn)
    {
      applyDisplaySettingsFromTouch(brightness, true);
      displayDirty = true;
      touchWakeOnlyThisGesture = true;
      return; // Wake-only first touch; never activate a hidden control.
    }

    if (brightnessOverlayOpen)
    {
      // Classified exactly once, from this gesture's one confirmed press coordinate - see
      // overlayTouchTarget's own comment for why this must never be redone from a later
      // sample. Geometry matches the release handler's own hit-tests further down exactly.
      const BrightnessOverlayLayout l = brightnessOverlayLayout();
      const int panelX = l.panelX;
      const int panelY = l.panelY;
      const int panelW = l.panelW;
      const int panelH = l.panelH;
      const int buttonY = l.buttonY;
      if (pointInside(x, y, l.minusX - 8, l.stepY - 8, l.stepW + 16, l.stepH + 16))
      {
        overlayTouchTarget = OverlayTouchTarget::Minus;
      }
      else if (pointInside(x, y, l.plusX - 8, l.stepY - 8, l.stepW + 16, l.stepH + 16))
      {
        overlayTouchTarget = OverlayTouchTarget::Plus;
      }
      else if (pointInside(x, y, l.screenX - 6, buttonY - 6, l.buttonW + 12, l.buttonH + 12))
      {
        overlayTouchTarget = OverlayTouchTarget::Screen;
      }
      else if (pointInside(x, y, l.soundX - 6, buttonY - 6, l.buttonW + 12, l.buttonH + 12))
      {
        overlayTouchTarget = OverlayTouchTarget::Sound;
      }
      else if (pointInside(x, y, l.flipX - 8, l.flipY - 6, l.flipW + 16, l.flipH + 12))
      {
        overlayTouchTarget = OverlayTouchTarget::Flip;
      }
      else if (pointInside(x, y, l.closeX - 6, buttonY - 6, l.buttonW + 12, l.buttonH + 12) || !pointInside(x, y, panelX, panelY, panelW, panelH))
      {
        overlayTouchTarget = OverlayTouchTarget::Close;
      }
      // else: dead space inside the panel - stays None, a no-op.

      pressHandledThisGesture = true;
      pressActionPending = overlayTouchTarget != OverlayTouchTarget::None;
      if (overlayTouchTarget == OverlayTouchTarget::Minus || overlayTouchTarget == OverlayTouchTarget::Plus)
      {
        // Backlight now (no SPI), percentage with the pending action.
        applyDisplaySettingsFromTouch(steppedBrightness(brightness, overlayTouchTarget == OverlayTouchTarget::Plus), true);
      }
    }
    else
    {
      pressActionPending = true;
    }
    return;
  }

  // touchWasDown == true: an already-confirmed, active gesture.
  if (irqLow)
  {
    // Still held. Cancel any release candidate in progress, restarting the hold only after a real
    // break in contact - see TOUCH_HOLD_BREAK_MS's comment. No SPI transaction here at
    // all - this is the whole point of the redesign: a tap or long-press spends zero further SPI
    // time while held.
    if (releaseCandidatePending && now - releaseCandidateSinceMs >= TOUCH_HOLD_BREAK_MS)
    {
      touchDownStartMs = now;
    }
    releaseCandidatePending = false;

    // Not while the hold window is open: a long-press does nothing there, and firing it would
    // swallow a slow tap on - or + (2026-12-11 review).
    if (!touchWakeOnlyThisGesture && !longPressFired && !pressHandledThisGesture && !brightnessOverlayOpen &&
        now - touchDownStartMs >= TOUCH_LONG_PRESS_MS)
    {
      // Fires once, mid-hold - see longPressFired's own comment. The release handler below
      // checks longPressFired and does nothing further for this contact either way, so
      // wherever the finger happens to lift (including right over a button that didn't
      // exist a moment ago) can't also act on it. Pure timestamp check - no SPI transaction
      // needed to fire a long-press.
      longPressFired = true;
      // Snapshot before calling - handleDashboardLongPress() is a no-op (early-returns with
      // no draw) if the overlay this same held contact already opened, or was already open
      // for some other reason, so only stamp lastDisplaySpiActivityMs when a draw actually
      // happened.
      bool overlayWasOpenBeforeLongPress = brightnessOverlayOpen;
      handleDashboardLongPress();
      if (!overlayWasOpenBeforeLongPress && brightnessOverlayOpen)
      {
        lastDisplaySpiActivityMs = millis();
      }
      if (brightnessOverlayOpen)
      {
        overlayOpenedThisGesture = true;
      }
      return;
    }

    return;
  }

  // irqLow == false: potential release. Never even start qualifying it inside the post-SPI
  // blackout window - a conversion that just finished (initial press or a drag sample) can
  // leave PENIRQ glitched/deasserted for a moment, which would otherwise look like a release.
  if (inPostSpiBlackout)
  {
    return;
  }

  // Qualify the release: TOUCH_RELEASE_STABLE_MS of continuous "T_IRQ high" ends the gesture and
  // re-arms the panel. See that constant's own comment (contact bounce on this resistive panel can
  // otherwise fire the tap/collapse action 2-3 times for one physical press). This is a pure GPIO+timestamp debounce - no SPI transaction involved at all.
  if (!releaseCandidatePending)
  {
    releaseCandidatePending = true;
    releaseCandidateSinceMs = now;
    return;
  }
  if (now - releaseCandidateSinceMs < TOUCH_RELEASE_STABLE_MS)
  {
    return;
  }
  releaseCandidatePending = false;
  touchWasDown = false;
  touchWakeOnlyThisGesture = false;
}

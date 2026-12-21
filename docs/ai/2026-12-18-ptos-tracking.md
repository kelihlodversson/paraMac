# ParaMac tracking on pt/OS

The Toolbox still calculates drag constraints and window geometry. Its
frontend publishes a drag region or the standard grow outline in screen
coordinates. The pTOS frontend clips it to the display and builds a CDIS
invert mask. A move can reuse the mask at a new origin. A different shape gets
fresh backing so an in-progress scanout can finish with the previous frame.

The CUIS pointer capture authorizes presentation and expires the preview on
button release, cancellation, or teardown. Clearing the outline also lets a
Toolbox drag leave its slop bounds and return while holding the same button.
The Toolbox tracking call leaves the display lock available to GEM clients.

ParaMac preserves the mouse button across keyboard suspension. It posts button
events with the physical modifiers carried by the CUIS edge and reads the
current physical modifiers for null events during tracking. Keyboard snapshots
continue to feed the guest KeyMap and key events. A separate CUIS capture-loss
notification aborts Toolbox drag and grow loops without posting a mouse-up.

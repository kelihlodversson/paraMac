# ParaMac desktop integration notes

- The Apple Event attribute APIs copy Macintosh bytes into their caller's
  buffers. Read event class and ID into `GUEST<>` values before using them as
  host integers. A plain integer reversed both codes on the little-endian
  pTOS targets and made queued startup events miss the installed handler.
- CUIS discovery uses the same eight-byte label and application type as
  `appl_search`. Quit delivery requires the current shutdown batch and the
  kernel's batch provenance. The native pump consumes the record and then
  lets the Macintosh handler run outside the pump so a save dialog can
  continue receiving input. The CUIS wait request needs a nonzero minimum
  when it includes mailbox readiness.
- Native TeraDesk uses a separate ELF process and passes its ARGV launch
  through `shel_writeve`. The test's `deskicons` section installs its
  background with `WF_NEWDESK`. The test checks the desktop registration
  and a painted background pixel before opening the associated document.

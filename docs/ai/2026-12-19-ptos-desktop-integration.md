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
- The TeraDesk regression supplies a local environment with `HOME`.
  The pinned libaes rejected the inherited classic environment while
  parsing the otherwise valid extended launch. TeraDesk supplies its local
  environment through the existing `SW_ENVIRON` launch field.

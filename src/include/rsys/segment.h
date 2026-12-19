#if !defined(_SEGMENT_H_)
#define _SEGMENT_H_


#include <SegmentLdr.h>
#include <optional>

namespace Executor
{
extern bool ROMlib_exit;

struct finderinfo
{
    GUEST_STRUCT;
    GUEST<INTEGER> message;
    GUEST<INTEGER> count;
    GUEST<AppFile[1]> files;
};

// Returns the index of a rejected launch argument.
extern std::optional<size_t> InitAppFiles(const std::vector<std::string>& files, bool requireApplication);
extern void empty_timer_queues();

extern void C_LoadSeg(INTEGER segno);

static_assert(sizeof(finderinfo) == 268);
}
#endif /* !_SEGMENT_H_ */

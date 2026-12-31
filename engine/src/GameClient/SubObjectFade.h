// OpenBFME. A draw module's permanent sub object records with their fade (BFME2 1.06 W3DScriptedModelDraw, draw + 0x68, 0x18 bytes each).
#ifndef OPENBFME_GAMECLIENT_SUBOBJECTFADE_H
#define OPENBFME_GAMECLIENT_SUBOBJECTFADE_H

#include <string>
#include <vector>

struct SubObjectRecord
{
	std::string name;
	bool hide = false;     ///< +0x04
	float fadeRate = 0.0f; ///< +0x08: opacity per client frame, negative for a hide; 0: Set_Hidden(hide) alone
	float opacity = 1.0f;  ///< +0x0C
	float waitRate = 0.0f; ///< +0x10
	float wait = 1.0f;     ///< +0x14: runs from 1 to 0 before the fade
};

namespace SubObjectFade
{
constexpr double CLIENT_FRAME_MS = 1000.0 / 30.0; ///< BfmeClientFramesPerSecond

// 0xC445D's permanent branch: the record of `name` (_strcmpi) takes the flag and the rates and starts its wait again but KEEPS its opacity; a new one
// starts at 0.9999 (a show, 0xBCA400) or 0.0001 (a hide, 0xBBB9B0), so a fade without an earlier record ends with its first step
void record(std::vector<SubObjectRecord> &records, const std::string &name, bool hide, float fadeRate, float waitRate);

inline bool waiting(const SubObjectRecord &r) { return r.waitRate > 0.0f && r.wait > 0.0f; }

// 0xB38F9 (0xB3960 .. 0xB39C1) for a record with a rate: one client frame. True: the opacity is to be applied (0xB3814); false: the wait went on
bool step(SubObjectRecord &r);
} // namespace SubObjectFade

#endif

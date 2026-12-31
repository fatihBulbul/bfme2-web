// OpenBFME. The fade half of SubObjectsUpgrade (BFME2 1.06): the rates the module hands its drawable, and the client hook that takes them.
#ifndef OPENBFME_GAMELOGIC_MODULE_SUBOBJECTSUPGRADEFADE_H
#define OPENBFME_GAMELOGIC_MODULE_SUBOBJECTSUPGRADEFADE_H

#include <string>

class Object;

namespace SubObjectsUpgradeFade
{
constexpr int CLIENT_FRAMES_PER_SECOND = 30; ///< BfmeClientFramesPerSecond (0xDBA4E8)

struct Rates
{
	float fade = 0.0f; ///< opacity per client frame (a hide passes its negative, 0x4B4F11); 0: shown or hidden at once
	float wait = 0.0f; ///< part of the wait before the fade that passes per client frame
};

// 0x4B4DBF: SkipFadeOnCreate leaves both rates 0; so does an object without a producer in its first 3 logic frames (`frame >= creation + 3` goes on)
inline Rates rates(float fadeTimeInSeconds, float waitBeforeFadeInSeconds, bool skipFadeOnCreate, bool hasProducer, unsigned frame, unsigned creationFrame)
{
	Rates r;
	if (skipFadeOnCreate || (!hasProducer && frame < creationFrame + 3u))
	{
		return r;
	}
	if (fadeTimeInSeconds != 0.0f)
	{
		r.fade = 1.0f / fadeTimeInSeconds / (float)CLIENT_FRAMES_PER_SECOND;
	}
	if (waitBeforeFadeInSeconds != 0.0f)
	{
		r.wait = 1.0f / waitBeforeFadeInSeconds / (float)CLIENT_FRAMES_PER_SECOND;
	}
	return r;
}
} // namespace SubObjectsUpgradeFade

// What an ObjectClientHooks with fading sub objects also is (ClientEventRecorder)
class SubObjectFadeHooks
{
public:
	virtual ~SubObjectFadeHooks() = default;
	// Drawable 0x2724FD with permanent = 1 and rates: every draw module's record of `name` (0xC445D)
	virtual void fadeSubObject(Object &obj, const std::string &name, bool visible, float fadeRate, float waitRate) = 0;
	// Drawable 0x2723ED: every draw module applies its records now (0xBAF7B), which is the fade's first step
	virtual void updateSubObjects(Object &obj) = 0;
};

#endif

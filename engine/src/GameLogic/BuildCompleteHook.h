// OpenBFME. GPL-3.0.
//
// Object::onBuildComplete's client half (BFME2 1.06 0x28CBFD): after the object's own modules, the create interfaces of its drawable's client modules
// (the lists at Drawable +0x154 and +0x150) are told. The simulation holds no drawable (S-810), so the call goes to the client's recorder, which is this too.
#pragma once

#include "GameLogic/GameLogic.h"
#include "GameLogic/Object/Object.h"

class BuildCompleteHook
{
public:
	virtual ~BuildCompleteHook() = default;
	virtual void buildComplete(Object &obj) = 0;
};

// after the object's own create interfaces
inline void tellClientBuildComplete(Object &obj)
{
	if (BuildCompleteHook *client = dynamic_cast<BuildCompleteHook *>(obj.clientHooks()))
	{
		client->buildComplete(obj);
	}
}

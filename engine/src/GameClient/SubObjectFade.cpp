// OpenBFME. See SubObjectFade.h.
#include "GameClient/SubObjectFade.h"

#include "Common/AsciiString.h"

void SubObjectFade::record(std::vector<SubObjectRecord> &records, const std::string &name, bool hide, float fadeRate, float waitRate)
{
	SubObjectRecord *r = nullptr;
	for (SubObjectRecord &have : records)
	{
		if (AsciiStringUtil::compareNoCase(have.name, name) == 0)
		{
			r = &have;
			break;
		}
	}
	if (!r)
	{
		records.emplace_back();
		r = &records.back();
		r->name = name;
		r->opacity = hide ? 0.0001f : 0.9999f;
	}
	r->hide = hide;
	r->fadeRate = fadeRate;
	r->waitRate = waitRate;
	r->wait = 1.0f;
}

bool SubObjectFade::step(SubObjectRecord &r)
{
	if (waiting(r))
	{
		r.wait -= r.waitRate;
		if (r.wait <= 0.0f)
		{
			r.wait = 0.0f;
		}
		return false;
	}
	r.opacity += r.fadeRate;
	if (r.opacity > 1.0f)
	{
		r.opacity = 1.0f;
	}
	else if (r.opacity < 0.0f)
	{
		r.opacity = 0.0f;
	}
	return true;
}

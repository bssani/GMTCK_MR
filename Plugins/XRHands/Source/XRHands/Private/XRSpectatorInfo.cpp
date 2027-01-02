#include "XRSpectatorInfo.h"

FXRSpectatorInfo::FGather& FXRSpectatorInfo::OnGather()
{
	static FGather Delegate;
	return Delegate;
}

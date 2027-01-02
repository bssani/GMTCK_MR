#include "EngineUtils.h"
#include "Modules/ModuleManager.h"
#include "XRPart.h"
#include "XRSeat.h"
#include "XRSeatsComponent.h"
#include "XRSpectatorInfo.h"
#include "XRVehiclePower.h"

class FXRVehicleModule : public FDefaultModuleImpl
{
	FDelegateHandle Gather;
	virtual void StartupModule() override { Gather = FXRSpectatorInfo::OnGather().AddStatic(&FXRVehicleModule::Tell); }
	virtual void ShutdownModule() override { FXRSpectatorInfo::OnGather().Remove(Gather); }

	static void Tell(const UWorld& World, FXRSpectatorInfo& Out)
	{
		for (TActorIterator<AXRPart> It(&World); It; ++It) { if (It->IsInUse()) { Out.InUse.Add(It->GetShownName()); } }
		if (const auto* Power = AXRVehiclePower::FindOnly(&World)) { Out.Add(FText::FromString(TEXT("Power")), FText::FromString(Power->IsOn() ? TEXT("On") : TEXT("Off"))); }
		const auto* Seats = UXRSeatsComponent::FindLocal(&World);
		if (const AXRSeat* Seat = Seats ? Seats->GetSeat() : nullptr) { Out.Add(FText::FromString(TEXT("Seat")), Seat->GetShownName()); }
	}
};

IMPLEMENT_MODULE(FXRVehicleModule, XRVehicle);

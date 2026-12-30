// Copyright GMTCK CX.
#include "MRControlStatus.h"
FString MRMissingMarkerNames(const FMRControlStatus& State)
{
	TArray<FString> Names;
	for (int32 Id : State.MissingMarkers) { Names.Add(FString::FromInt(Id)); }
	return FString::Join(Names, TEXT(" and "));
}
FMRControlStatusText MRDescribeControlStatus(const FMRControlStatus& S)
{
	switch (S.Stage)
	{
	case EMRControlStage::Starting: return {TEXT("Starting the headset session"), TEXT("MR switches on as soon as the headset is ready.")};
	case EMRControlStage::NoHeadset: return {TEXT("Headset not running"), TEXT("MR and markers need a running headset session. Showing VR until it starts.")};
	case EMRControlStage::Waiting: return {FString::Printf(TEXT("Waiting for markers · %d of %d in view"), S.RequiredMarkers.Num()-S.MissingMarkers.Num(), S.RequiredMarkers.Num()), FString::Printf(TEXT("Show marker %s to the headset. The car stays where it is until every marker is in view."), *MRMissingMarkerNames(S))};
	case EMRControlStage::Settling: return {TEXT("Reading markers"), FString::Printf(TEXT("Hold the view steady. Averaging every marker for %.1f s."), S.SettleSeconds)};
	case EMRControlStage::Saving: return {TEXT("Saving alignment"), TEXT("Averaging every marker. Hold the view steady.")};
	case EMRControlStage::Adjusted: return {TEXT("Adjusted · not saved"), S.MissingMarkers.IsEmpty() ? TEXT("Save alignment to reuse this position next session.") : FString::Printf(TEXT("Show marker %s to save."), *MRMissingMarkerNames(S))};
	case EMRControlStage::Aligned:
		switch (S.Restore)
		{
		case EMRControlRestore::World: return {TEXT("Aligned · saved position reused"), FString::Printf(TEXT("Tracking origin unchanged. Largest marker shift %.2f cm."), S.OriginMovement)};
		case EMRControlRestore::Markers: return {TEXT("Aligned · recalculated from markers"), FString::Printf(TEXT("Tracking origin moved %.2f cm since the save, so the position came from %d markers."), S.OriginMovement, S.RequiredMarkers.Num())};
		case EMRControlRestore::Saved: return {TEXT("Aligned · saved"), TEXT("Saved just now. The next session reuses this position.")};
		default: return {TEXT("Aligned from markers"), TEXT("Nothing saved for this vehicle yet. Fine-adjust if needed, then save.")};
		}
	default: return {TEXT("Not calibrated"), TEXT("")};
	}
}

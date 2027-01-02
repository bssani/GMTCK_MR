// Copyright GMTCK CX.

#include "MRMarkerProfile.h"

#include "Misc/Paths.h"

FString UMRMarkerProfile::GetCalibrationId() const
{
	FString Id = CalibrationId.TrimStartAndEnd();
	if (Id.IsEmpty())
	{
		Id = GetName();
	}

	// The id ends up in a path, and it is authored by hand — a space or a slash would silently
	// produce a file nobody can find.
	return FPaths::MakeValidFileName(Id, TEXT('_'));
}

bool UMRMarkerProfile::FindEntry(int32 MarkerId, FMRMarkerEntry& OutEntry) const
{
	for (const FMRMarkerEntry& Entry : Markers)
	{
		if (Entry.MarkerId == MarkerId)
		{
			OutEntry = Entry;
			return true;
		}
	}
	return false;
}

FMRMarkerEntry* UMRMarkerProfile::GetEntryMutable(int32 MarkerId)
{
	for (FMRMarkerEntry& Entry : Markers)
	{
		if (Entry.MarkerId == MarkerId)
		{
			return &Entry;
		}
	}
	return nullptr;
}

EMRMarkerRole UMRMarkerProfile::GetRole(int32 MarkerId) const
{
	FMRMarkerEntry Entry;
	return FindEntry(MarkerId, Entry) ? Entry.Role : EMRMarkerRole::Reserved;
}

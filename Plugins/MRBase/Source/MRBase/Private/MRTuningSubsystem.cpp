// Copyright GMTCK CX.

#include "MRTuningSubsystem.h"
#include "MRAdvancedSettings.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRTuning, Log, All);

namespace
{
	bool IsTunableLive(const FMRTunable& Tunable)
	{
		return Tunable.Owner.IsExplicitlyNull() || Tunable.Owner.IsValid();
	}

	bool IsClampedKind(EMRTunableKind Kind)
	{
		return Kind == EMRTunableKind::Bool || Kind == EMRTunableKind::Float || Kind == EMRTunableKind::Choice;
	}
}

void UMRTuningSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadFromDisk();
}

bool UMRTuningSubsystem::Register(FMRTunable Tunable)
{
	MRAdvancedSettings::Describe(Tunable);
	if (Tunable.Id.IsNone())
	{
		return false;
	}

	// A component destroyed without EndPlay leaves rows behind; drop them before checking for duplicates.
	Tunables.RemoveAll([](const FMRTunable& Existing) { return !IsTunableLive(Existing); });

	if (const FMRTunable* Existing = Find(Tunable.Id))
	{
		UE_LOG(LogMRTuning, Warning, TEXT("Tunable '%s' is already registered by %s; ignoring the one from %s."),
			*Tunable.Id.ToString(), *GetNameSafe(Existing->Owner.Get()), *GetNameSafe(Tunable.Owner.Get()));
		return false;
	}

	if (Tunable.Kind == EMRTunableKind::Bool)
	{
		Tunable.Min = 0.0f;
		Tunable.Max = 1.0f;
	}
	else if (Tunable.Kind == EMRTunableKind::Choice)
	{
		Tunable.Min = 0.0f;
		Tunable.Max = static_cast<float>(FMath::Max(0, Tunable.Options.Num() - 1));
	}

	// The saved value goes in before the row is visible, so the feature starts where the operator left it.
	if (Tunable.bPersist && Tunable.Set)
	{
		if (const float* Saved = SavedValues.Find(Tunable.Id))
		{
			Tunable.Set(FMath::Clamp(*Saved, Tunable.Min, Tunable.Max));
			UE_LOG(LogMRTuning, Log, TEXT("Tunable '%s' restored to %g"), *Tunable.Id.ToString(), *Saved);
		}
	}

	Tunables.Add(MoveTemp(Tunable));
	OnTunablesChanged.Broadcast();
	return true;
}

void UMRTuningSubsystem::UnregisterOwner(const UObject* Owner)
{
	const int32 Removed = Tunables.RemoveAll([Owner](const FMRTunable& Tunable)
	{
		return Tunable.Owner.Get() == Owner || !IsTunableLive(Tunable);
	});
	if (Removed > 0)
	{
		OnTunablesChanged.Broadcast();
	}
}

TArray<const FMRTunable*> UMRTuningSubsystem::GetTunables() const
{
	TArray<const FMRTunable*> Live;
	for (const FMRTunable& Tunable : Tunables)
	{
		if (IsTunableLive(Tunable))
		{
			Live.Add(&Tunable);
		}
	}
	return Live;
}

const FMRTunable* UMRTuningSubsystem::Find(FName Id) const
{
	for (const FMRTunable& Tunable : Tunables)
	{
		if (Tunable.Id == Id && IsTunableLive(Tunable))
		{
			return &Tunable;
		}
	}
	return nullptr;
}

bool UMRTuningSubsystem::ApplyValue(FName Id, float Value, bool bSave)
{
	const FMRTunable* Tunable = Find(Id);
	if (!Tunable || !Tunable->Set)
	{
		return false;
	}

	const float Applied = IsClampedKind(Tunable->Kind) ? FMath::Clamp(Value, Tunable->Min, Tunable->Max) : Value;
	Tunable->Set(Applied);

	if (bSave && Tunable->bPersist)
	{
		SavedValues.Add(Id, Applied);
		SaveToDisk();
	}
	return true;
}

bool UMRTuningSubsystem::ResetToDefault(FName Id)
{
	const FMRTunable* Tunable = Find(Id);
	if (!Tunable)
	{
		return false;
	}
	const float Default = Tunable->Default;
	const bool bApplied = ApplyValue(Id, Default, /*bSave*/ false);
	if (SavedValues.Remove(Id) > 0)
	{
		SaveToDisk();
	}
	return bApplied;
}

bool UMRTuningSubsystem::GetSavedValue(FName Id, float& OutValue) const
{
	const float* Saved = SavedValues.Find(Id);
	if (Saved) { OutValue = *Saved; }
	return Saved != nullptr;
}

void UMRTuningSubsystem::SaveValue(FName Id, float Value)
{
	SavedValues.Add(Id, Value);
	SaveToDisk();
}

bool UMRTuningSubsystem::IsTunableEnabled(FName Id) const
{
	const FMRTunable* Tunable = Find(Id);
	return !Tunable || !Tunable->IsEnabled || Tunable->IsEnabled();
}

TArray<FName> UMRTuningSubsystem::GetTunableIds() const
{
	TArray<FName> Ids;
	for (const FMRTunable* Tunable : GetTunables())
	{
		Ids.Add(Tunable->Id);
	}
	return Ids;
}

float UMRTuningSubsystem::GetTunableValue(FName Id) const
{
	const FMRTunable* Tunable = Find(Id);
	return (Tunable && Tunable->Get) ? Tunable->Get() : 0.0f;
}

bool UMRTuningSubsystem::SetTunableValue(FName Id, float Value)
{
	return ApplyValue(Id, Value, /*bSave*/ true);
}

bool UMRTuningSubsystem::InvokeTunable(FName Id, float Direction)
{
	const FMRTunable* Tunable = Find(Id);
	if (!Tunable)
	{
		return false;
	}
	if ((Tunable->Kind == EMRTunableKind::Action || Tunable->Kind == EMRTunableKind::Entry) && Tunable->Invoke)
	{
		Tunable->Invoke();
		return true;
	}
	if (Tunable->Kind == EMRTunableKind::Stepper && Tunable->Step)
	{
		Tunable->Step(Direction);
		return true;
	}
	return false;
}

FString UMRTuningSubsystem::GetTunableText(FName Id) const
{
	const FMRTunable* Tunable = Find(Id);
	if (!Tunable)
	{
		return FString();
	}
	if (Tunable->Text)
	{
		return Tunable->Text().ToString();
	}
	return Tunable->Get ? FString::SanitizeFloat(Tunable->Get()) : FString();
}

bool UMRTuningSubsystem::SetTunableText(FName Id, const FString& Text)
{
	const FMRTunable* Tunable = Find(Id);
	if (!Tunable || !Tunable->SetText) { return false; }
	Tunable->SetText(Text);
	return true;
}

FString UMRTuningSubsystem::GetTuningFilePath() const
{
	return FPaths::ProjectSavedDir() / TEXT("MRBase") / TEXT("Tuning.json");
}

void UMRTuningSubsystem::LoadFromDisk()
{
	SavedValues.Reset();

	const FString Path = GetTuningFilePath();
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		return;   // first run on this PC
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		UE_LOG(LogMRTuning, Warning, TEXT("Could not parse %s; starting from defaults."), *Path);
		return;
	}

	const TSharedPtr<FJsonObject>* Values = nullptr;
	if (Root->TryGetObjectField(TEXT("values"), Values) && Values && Values->IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Values)->Values)
		{
			double Number = 0.0;
			if (Pair.Value.IsValid() && Pair.Value->TryGetNumber(Number))
			{
				SavedValues.Add(FName(*Pair.Key), static_cast<float>(Number));
			}
		}
	}
	// 새 키가 없을 때만 옛 노출을 양쪽 프리셋으로 이관함.
	if (!SavedValues.Contains("Display.MRExposure") && !SavedValues.Contains("Display.VRExposure"))
	{
		if (const float* Legacy = SavedValues.Find("Display.Exposure"))
		{
			const float Value = *Legacy;
			SavedValues.Add("Display.MRExposure", Value);
			SavedValues.Add("Display.VRExposure", Value);
		}
	}
	UE_LOG(LogMRTuning, Log, TEXT("Loaded %d tuned value(s) from %s"), SavedValues.Num(), *Path);
}

void UMRTuningSubsystem::SaveToDisk() const
{
	TSharedRef<FJsonObject> Values = MakeShared<FJsonObject>();
	for (const TPair<FName, float>& Pair : SavedValues)
	{
		Values->SetNumberField(Pair.Key.ToString(), Pair.Value);
	}

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("savedAt"), FDateTime::Now().ToString());
	Root->SetStringField(TEXT("note"), TEXT("Session tuning for this PC. Delete a line, or the file, to go back to defaults."));
	Root->SetObjectField(TEXT("values"), Values);

	FString Text;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Text);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		return;
	}

	const FString Path = GetTuningFilePath();
	// SaveStringToFile does not create directories, and Saved/MRBase may not exist yet.
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), /*Tree*/ true);
	if (!FFileHelper::SaveStringToFile(Text, *Path))
	{
		UE_LOG(LogMRTuning, Warning, TEXT("Failed to write %s"), *Path);
	}
}

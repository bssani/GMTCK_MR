// Copyright GMTCK CX.
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Common/TcpSocketBuilder.h"
#include "Components/ChildActorComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/TextureLightProfile.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "IWebSocket.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "../MRAmbientLightComponent.h"
#include "../MRInfotainmentSubsystem.h"
#include "SocketSubsystem.h"
#include "UObject/StrongObjectPtr.h"
#include "WebSocketsModule.h"
#include "XRRecordSubsystem.h"

namespace
{
	struct FInfotainmentWorld
	{
		TStrongObjectPtr<UGameInstance> GI;
		UWorld* World = nullptr;
		UMRInfotainmentSubsystem* Link = nullptr;
		FInfotainmentWorld()
		{
			GI.Reset(NewObject<UGameInstance>(GEngine));
			GI->InitializeStandalone();
			World = GI->GetWorld();
			World->InitializeActorsForPlay(FURL());
			World->GetWorldSettings()->NotifyBeginPlay();
			Link = GI->GetSubsystem<UMRInfotainmentSubsystem>();
		}
		~FInfotainmentWorld()
		{
			World->EndPlay(EEndPlayReason::Quit);
			World->DestroyWorld(false);
			GI->Shutdown();
			GEngine->DestroyWorldContext(World);
		}
	};

	// 같은 PC에서 시험을 나눠 돌려도 겹치지 않게 빈 포트를 받음.
	int32 TakeFreePort()
	{
		FSocket* Probe = FTcpSocketBuilder(TEXT("InfotainmentTest")).BoundToEndpoint(FIPv4Endpoint(FIPv4Address::InternalLoopback, 0)).Build();
		const int32 Port = Probe ? Probe->GetPortNo() : 0;
		if (Probe) { ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Probe); }
		return Port;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInfotainmentMessageTest, "GMTCK_MR.Infotainment.Messages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInfotainmentMessageTest::RunTest(const FString& Parameters)
{
	FInfotainmentWorld Test;
	UMRInfotainmentSubsystem& Link = *Test.Link;
	TestFalse(TEXT("No port is opened without a car that uses it"), Link.IsOpen());
	int32 Changes = 0;
	Link.OnAmbientLightChanged.AddLambda([&Changes] { ++Changes; });

	TestTrue(TEXT("Color"), Link.HandleMessage(TEXT("{\"type\":\"ambient\",\"color\":\"#ff9A1f\"}")));
	TestEqual(TEXT("Color is used"), Link.GetAmbientLight().Color, FColor(255, 154, 31));
	TestTrue(TEXT("The rest stays"), Link.GetAmbientLight().bOn && Link.GetAmbientLight().Brightness == 60);
	TestTrue(TEXT("Brightness"), Link.HandleMessage(TEXT("{\"type\":\"ambient\",\"brightness\":0}")));
	TestTrue(TEXT("Power"), Link.HandleMessage(TEXT("{\"type\":\"ambient\",\"on\":false}")));
	TestEqual(TEXT("State for the screen"), Link.MakeState(), FString(TEXT("{\"type\":\"ambient\",\"on\":false,\"color\":\"#FF9A1F\",\"brightness\":0}")));
	TestEqual(TEXT("Each message changes the car once"), Changes, 3);

	const TCHAR* Bad[] = {
		TEXT(""), TEXT("hello"), TEXT("[]"), TEXT("{}"), TEXT("{\"type\":\"ambient\"}"), TEXT("{\"type\":\"seat\",\"on\":true}"), TEXT("{\"on\":true}"),
		TEXT("{\"type\":\"ambient\",\"on\":1}"), TEXT("{\"type\":\"ambient\",\"on\":\"yes\"}"), TEXT("{\"type\":\"ambient\",\"on\":null}"),
		TEXT("{\"type\":\"ambient\",\"color\":\"red\"}"), TEXT("{\"type\":\"ambient\",\"color\":\"#12345\"}"), TEXT("{\"type\":\"ambient\",\"color\":\"#GG0000\"}"), TEXT("{\"type\":\"ambient\",\"color\":255}"),
		TEXT("{\"type\":\"ambient\",\"brightness\":101}"), TEXT("{\"type\":\"ambient\",\"brightness\":-1}"), TEXT("{\"type\":\"ambient\",\"brightness\":\"50\"}"), TEXT("{\"type\":\"ambient\",\"brightness\":1e999}"),
		// 앞의 값이 맞아도 뒤가 틀리면 아무것도 바꾸지 않음.
		TEXT("{\"type\":\"ambient\",\"on\":true,\"color\":\"#FFFFFF\",\"brightness\":500}") };
	for (const TCHAR* Message : Bad) { TestFalse(FString(TEXT("Refused: ")) + Message, Link.HandleMessage(Message)); }
	TestEqual(TEXT("Bad messages change nothing"), Changes, 3);
	TestFalse(TEXT("Still off"), Link.GetAmbientLight().bOn);

	FMRAmbientLight Wild;
	Wild.Brightness = 900;
	Link.SetAmbientLight(Wild);
	TestEqual(TEXT("Blueprint values are limited"), Link.GetAmbientLight().Brightness, 100);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInfotainmentRecordTest, "GMTCK_MR.Infotainment.Record",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInfotainmentRecordTest::RunTest(const FString& Parameters)
{
	FInfotainmentWorld Test;
	UXRRecordSubsystem* Record = Test.GI->GetSubsystem<UXRRecordSubsystem>();
	Record->RootFolder = FPaths::CreateTempFilename(*FPaths::ProjectIntermediateDir(), TEXT("Infotainment"), TEXT(""));
	TestTrue(TEXT("Works without a recording"), Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"on\":false}")));
	if (!TestTrue(TEXT("Recording"), Record->StartRecording(1))) { return false; }
	Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"color\":\"#25C267\"}"));
	Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"color\":\"#25C267\"}"));
	Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"brightness\":80}"));
	Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"on\":true}"));
	Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"brightness\":800}"));
	// 사람이 누른 것이 아님.
	Test.Link->SetAmbientLight(FMRAmbientLight());
	Record->StopRecording();
	FString Text;
	FFileHelper::LoadFileToString(Text, *(Record->GetFolder() / TEXT("events.csv")));
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	Lines = Lines.FilterByPredicate([](const FString& Line) { return Line.Contains(TEXT("screen,")); });
	if (TestEqual(TEXT("One row for each press"), Lines.Num(), 4))
	{
		TestTrue(TEXT("Color"), Lines[0].Contains(TEXT("screen,ambient_color,")) && Lines[0].Contains(TEXT("#25C267")));
		TestTrue(TEXT("The same color again"), Lines[1].Contains(TEXT("ambient_color")));
		TestTrue(TEXT("Brightness"), Lines[2].Contains(TEXT("screen,ambient_brightness,80")));
		TestTrue(TEXT("Power"), Lines[3].Contains(TEXT("screen,ambient_power,1")));
	}
	IFileManager::Get().DeleteDirectory(*Record->RootFolder, false, true);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInfotainmentLightTest, "GMTCK_MR.Infotainment.AmbientLight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInfotainmentLightTest::RunTest(const FString& Parameters)
{
	FInfotainmentWorld Test;
	Test.Link->Port = TakeFreePort();
	AActor* Car = Test.World->SpawnActor<AActor>();
	const auto Add = [Car](auto* Part, bool bTagged)
	{
		if (bTagged) { Part->ComponentTags.Add(TEXT("Ambient")); }
		if (Car->GetRootComponent()) { Part->SetupAttachment(Car->GetRootComponent()); } else { Car->SetRootComponent(Part); }
		Part->SetMobility(EComponentMobility::Movable);
		Part->RegisterComponent();
		return Part;
	};
	UPointLightComponent* Lamp = Add(NewObject<UPointLightComponent>(Car), true);
	UPointLightComponent* Other = Add(NewObject<UPointLightComponent>(Car), false);
	UStaticMeshComponent* Strip = NewObject<UStaticMeshComponent>(Car);
	Strip->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Add(Strip, true);
	Lamp->SetIntensity(200.f);
	Other->SetIntensity(200.f);
	UPointLightComponent* Exposure = Add(NewObject<UPointLightComponent>(Car), true);
	Exposure->SetIntensityUnits(ELightUnits::EV);
	Exposure->SetIntensity(3.f);
	// IES 밝기를 쓰는 조명은 Intensity를 무시함.
	UPointLightComponent* Profile = Add(NewObject<UPointLightComponent>(Car), true);
	Profile->IESTexture = NewObject<UTextureLightProfile>(Car);
	Profile->IESTexture->Brightness = 500.f;
	Profile->IESTexture->TextureMultiplier = 1.f;
	Profile->bUseIESBrightness = true;
	// 빨강만 켜므로 R이 실제로 나가는 밝기임.
	const auto Output = [](const ULightComponent* Light) { return Light->GetColoredLightBrightness().R / Light->ComputeLightBrightness(); };
	FMRAmbientLight Red;
	Red.Color = FColor::Red;
	Red.Brightness = 50;
	Test.Link->SetAmbientLight(Red);

	UMRAmbientLightComponent* Ambient = NewObject<UMRAmbientLightComponent>(Car);
	Ambient->RegisterComponent();
	TestTrue(TEXT("A car that comes later gets the chosen color"), Lamp->GetLightColor().R > 0.f && Lamp->GetLightColor().G == 0.f && Lamp->GetLightColor().B == 0.f);
	TestTrue(TEXT("Lights without the tag stay"), Other->GetLightColor() == FLinearColor::White && Other->Intensity == 200.f);
	const UPointLightComponent* Followers[] = { Lamp, Exposure, Profile };
	const auto TestLevel = [&](const TCHAR* What, float Level)
	{
		for (const UPointLightComponent* Light : Followers) { TestEqual(FString::Printf(TEXT("%s, %s"), What, *Light->GetName()), Output(Light), Level, 0.005f); }
		TestTrue(TEXT("The intensity in the Blueprint is kept"), Lamp->Intensity == 200.f && Exposure->Intensity == 3.f);
	};
	TestLevel(TEXT("Half"), 0.5f);

	FLinearColor Glow;
	const UMaterialInstanceDynamic* Material = Cast<UMaterialInstanceDynamic>(Strip->GetMaterial(0));
	if (TestNotNull(TEXT("Strip material"), Material))
	{
		TestTrue(TEXT("The material has the Color parameter"), Material->Parent->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")), Glow));
		TestTrue(TEXT("Strip glows at half"), Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")), Glow) && FMath::IsNearlyEqual(Glow.R, Ambient->StripGlow * 0.5f) && Glow.R > 0.f && Glow.G == 0.f);
		Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"brightness\":100}"));
		TestLevel(TEXT("Full"), 1.f);
		Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"on\":false}"));
		TestLevel(TEXT("Off"), 0.f);
		for (const UPointLightComponent* Light : Followers) { TestTrue(TEXT("Completely off"), Light->GetColoredLightBrightness() == FLinearColor(0.f, 0.f, 0.f, Light->GetColoredLightBrightness().A)); }
		TestTrue(TEXT("Strip off"), Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")), Glow) && Glow.R == 0.f);
		Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"on\":true}"));
		TestLevel(TEXT("On again"), 1.f);
	}
	// 내린 차가 알림을 받지 않음.
	Car->Destroy();
	TestTrue(TEXT("Works after the car is gone"), Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"brightness\":20}")));
	return true;
}

// 태그나 마스크 설정이 빠진 애셋은 오류 없이 그냥 안 바뀜.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInfotainmentExampleTest, "GMTCK_MR.Infotainment.ExampleAssets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInfotainmentExampleTest::RunTest(const FString& Parameters)
{
	UClass* CarClass = LoadClass<AActor>(nullptr, TEXT("/Game/Examples/BP_ExampleAmbientCar.BP_ExampleAmbientCar_C"));
	if (!TestNotNull(TEXT("Example car"), CarClass)) { return false; }
	FInfotainmentWorld Test;
	Test.Link->Port = TakeFreePort();
	const AActor* Car = Test.World->SpawnActor<AActor>(CarClass);
	TestNotNull(TEXT("Ambient light"), Car->FindComponentByClass<UMRAmbientLightComponent>());
	Test.Link->HandleMessage(TEXT("{\"type\":\"ambient\",\"color\":\"#00FF00\",\"brightness\":50}"));

	int32 Lamps = 0, Strips = 0;
	TInlineComponentArray<USceneComponent*> Parts;
	Car->GetComponents(Parts);
	for (const USceneComponent* Part : Parts)
	{
		if (const UPointLightComponent* Lamp = Cast<UPointLightComponent>(Part))
		{
			++Lamps;
			TestTrue(Lamp->GetName() + TEXT(" follows the screen"), Lamp->GetLightColor().G > 0.f && Lamp->GetLightColor().R == 0.f && Lamp->Intensity > 0.f);
		}
		else if (const UStaticMeshComponent* Mesh = Cast<UStaticMeshComponent>(Part); Mesh && Mesh->GetName().StartsWith(TEXT("Strip")))
		{
			++Strips;
			FLinearColor Glow;
			const UMaterialInterface* Material = Mesh->GetMaterial(0);
			TestTrue(Mesh->GetName() + TEXT(" follows the screen"), Material && Material->GetVectorParameterValue(FMaterialParameterInfo(TEXT("Color")), Glow) && Glow.G > 0.f && Glow.R == 0.f);
		}
	}
	TestEqual(TEXT("Lamps"), Lamps, 2);
	TestEqual(TEXT("Light strips"), Strips, 3);

	const UChildActorComponent* Slot = Car->FindComponentByClass<UChildActorComponent>();
	const AActor* Screen = Slot ? Slot->GetChildActor() : nullptr;
	const UStaticMeshComponent* Mask = Screen ? Screen->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (TestNotNull(TEXT("Hole for the real screen"), Mask))
	{
		TestTrue(TEXT("The hole writes custom depth"), Mask->bRenderCustomDepth != 0);
		TestFalse(TEXT("The hole is not drawn"), Mask->bRenderInMainPass != 0);
		TestFalse(TEXT("The hole does not write scene depth"), Mask->bRenderInDepthPass != 0);
		TestTrue(TEXT("Scale is the size in cm / 100"), Mask->Bounds.GetBox().GetSize().Equals(FVector(2, 37, 23.5), 0.1));
	}
	return true;
}

// 실제 소켓으로 붙음. 포트를 여닫고 기다려야 해서 여러 프레임에 걸쳐 돎.
// 엔진이 소켓을 더 오래 갖고 있어, 시험이 끝난 뒤에 온 알림은 버려야 함.
struct FInfotainmentSocketState : TSharedFromThis<FInfotainmentSocketState>
{
	TUniquePtr<FInfotainmentWorld> App, Second;
	TSharedPtr<IWebSocket> Screen, Stranger;
	TArray<FString> Answers;
	bool bStrangerIn = false, bStrangerRefused = false, bClosed = false;
	int32 Step = 0;
	int32 Waited = 0;
	int32 Port = 0;
	double Deadline = 0;

	TSharedPtr<IWebSocket> Connect(const TMap<FString, FString>& Headers)
	{
		return FModuleManager::LoadModuleChecked<FWebSocketsModule>(TEXT("WebSockets")).CreateWebSocket(FString::Printf(TEXT("ws://127.0.0.1:%d"), Port), FString(), Headers);
	}
	void ConnectScreen()
	{
		Answers.Reset();
		bClosed = false;
		// 엔진 클라이언트는 스스로 http://127.0.0.1을 출처로 보냄.
		Screen = Connect({});
		// 엔진 서버는 글자도 이진 형식으로 보냄.
		Screen->OnRawMessage().AddSPLambda(this, [this](const void* Data, SIZE_T Size, SIZE_T Left)
		{
			const FUTF8ToTCHAR Text(static_cast<const ANSICHAR*>(Data), static_cast<int32>(Size));
			Answers.Add(FString::ConstructFromPtrSize(Text.Get(), Text.Length()));
		});
		Screen->OnClosed().AddSPLambda(this, [this](int32, const FString&, bool) { bClosed = true; });
		Screen->OnConnectionError().AddSPLambda(this, [this](const FString&) { bClosed = true; });
		Screen->Connect();
	}
};

DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FInfotainmentSocketSteps, FAutomationTestBase*, Test, TSharedRef<FInfotainmentSocketState>, State);
bool FInfotainmentSocketSteps::Update()
{
	FInfotainmentSocketState& S = *State;
	const auto Next = [&S] { ++S.Step; S.Deadline = FPlatformTime::Seconds() + 15.0; return false; };
	const auto End = [&S] { S.Screen.Reset(); S.Stranger.Reset(); S.App.Reset(); S.Second.Reset(); return true; };
	if (S.Step > 0 && FPlatformTime::Seconds() > S.Deadline)
	{
		Test->AddError(FString::Printf(TEXT("Timed out at step %d"), S.Step));
		return End();
	}
	UMRInfotainmentSubsystem* Link = S.App ? S.App->Link : nullptr;
	switch (S.Step)
	{
	case 0:
		S.Port = TakeFreePort();
		S.App = MakeUnique<FInfotainmentWorld>();
		S.App->Link->Port = S.Port;
		S.App->Link->Open();
		return Next();
	case 1:
		if (!Link->IsOpen()) { return false; }
		S.ConnectScreen();
		S.Stranger = S.Connect({ { TEXT("Origin"), TEXT("https://example.com") } });
		S.Stranger->OnConnected().AddSPLambda(&S, [&S] { S.bStrangerIn = true; });
		S.Stranger->OnConnectionError().AddSPLambda(&S, [&S](const FString&) { S.bStrangerRefused = true; });
		S.Stranger->OnClosed().AddSPLambda(&S, [&S](int32, const FString&, bool) { S.bStrangerRefused = true; });
		S.Stranger->Connect();
		return Next();
	case 2:
		if (S.Answers.IsEmpty() || !S.bStrangerRefused) { return false; }
		Test->TestEqual(TEXT("The screen gets the state when it connects"), S.Answers[0], Link->MakeState());
		Test->TestFalse(TEXT("A web site cannot connect"), S.bStrangerIn);
		Test->TestEqual(TEXT("One screen"), Link->GetScreenCount(), 1);
		S.Answers.Reset();
		S.Screen->Send(TEXT("{\"type\":\"ambient\",\"color\":\"#FF3B3B\"}"));
		return Next();
	case 3:
		if (S.Answers.IsEmpty()) { return false; }
		Test->TestEqual(TEXT("A press reaches the car"), Link->GetAmbientLight().Color, FColor(255, 59, 59));
		Test->TestEqual(TEXT("The screen shows the new value"), S.Answers.Last(), Link->MakeState());
		S.Answers.Reset();
		S.Screen->Send(TEXT("nonsense"));
		return Next();
	case 4:
		if (S.Answers.IsEmpty()) { return false; }
		Test->TestEqual(TEXT("A bad message is answered with the state"), S.Answers.Last(), Link->MakeState());
		// 같은 포트를 쓰는 두 번째 앱.
		S.Second = MakeUnique<FInfotainmentWorld>();
		S.Second->Link->Port = S.Port;
		S.Second->Link->Open();
		S.Waited = 0;
		return Next();
	case 5:
		if (++S.Waited < 5) { return false; }
		Test->TestFalse(TEXT("Two apps do not share the screen"), S.Second->Link->IsOpen());
		// 앱을 끄면 화면이 알아야 다시 붙을 수 있음.
		S.App.Reset();
		return Next();
	case 6:
		if (!S.bClosed || !S.Second->Link->IsOpen()) { return false; }
		// 먼저 켠 앱을 끄면 다음 앱이 저절로 포트를 엶.
		S.App = MoveTemp(S.Second);
		S.ConnectScreen();
		return Next();
	case 7:
		if (S.Answers.IsEmpty()) { return false; }
		S.Screen->Close();
		return Next();
	default:
		if (Link->GetScreenCount() > 0) { return false; }
		Link->SetAmbientLight(FMRAmbientLight());
		return End();
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInfotainmentSocketTest, "GMTCK_MR.Infotainment.Socket",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInfotainmentSocketTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FInfotainmentSocketSteps(this, MakeShared<FInfotainmentSocketState>()));
	return true;
}
#endif

// Copyright GMTCK CX.
#include "MRInfotainmentSubsystem.h"

#include "Common/TcpSocketBuilder.h"
#include "Dom/JsonObject.h"
#include "INetworkingWebSocket.h"
#include "IWebSocketNetworkingModule.h"
#include "IWebSocketServer.h"
#include "Interfaces/IPv4/IPv4Endpoint.h"
#include "Modules/ModuleManager.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SocketSubsystem.h"
#include "XRRecordSubsystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogMRInfotainment, Log, All);

namespace
{
	constexpr int32 MaxScreenMessageBytes = 1024;

	FString ToHtmlColor(const FColor& Color)
	{
		return FString::Printf(TEXT("#%02X%02X%02X"), Color.R, Color.G, Color.B);
	}

	bool ReadHtmlColor(const FString& Text, FColor& Out)
	{
		if (Text.Len() != 7 || Text[0] != TEXT('#')) { return false; }
		for (int32 Index = 1; Index < 7; ++Index) { if (!FChar::IsHexDigit(Text[Index])) { return false; } }
		Out = FColor::FromHex(Text);
		return true;
	}

	// 보통 웹사이트가 이 PC의 포트에 붙는 것을 막음. 파일로 연 페이지의 출처가 null이라 null은 받아야 함.
	// 격리된 iframe도 null이라 완전한 보안은 아님. 조명보다 중요한 것을 맡기려면 따로 인증해야 함.
	EWebsocketConnectionFilterResult FilterScreen(FString Origin, FString ClientIP)
	{
		const bool bLocal = Origin.IsEmpty() || Origin == TEXT("null") || Origin.StartsWith(TEXT("file:"))
			|| Origin == TEXT("http://localhost") || Origin.StartsWith(TEXT("http://localhost:"))
			|| Origin == TEXT("http://127.0.0.1") || Origin.StartsWith(TEXT("http://127.0.0.1:"));
		if (!bLocal) { UE_LOG(LogMRInfotainment, Warning, TEXT("Refused a page from %s"), *Origin); }
		return bLocal ? EWebsocketConnectionFilterResult::ConnectionAccepted : EWebsocketConnectionFilterResult::ConnectionRefused;
	}

	// 엔진 서버는 포트를 다른 앱과 나눠 써도 성공으로 답해, 누른 것이 다른 앱으로 갈 수 있음.
	bool IsPortFree(int32 Port)
	{
		FSocket* Probe = FTcpSocketBuilder(TEXT("MRInfotainmentProbe")).BoundToEndpoint(FIPv4Endpoint(FIPv4Address::InternalLoopback, Port)).Build();
		if (!Probe) { return false; }
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Probe);
		return true;
	}
}

UMRInfotainmentSubsystem::UMRInfotainmentSubsystem() = default;
UMRInfotainmentSubsystem::UMRInfotainmentSubsystem(FVTableHelper& Helper) : Super(Helper) {}
UMRInfotainmentSubsystem::~UMRInfotainmentSubsystem() = default;

void UMRInfotainmentSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Record = Collection.InitializeDependency<UXRRecordSubsystem>();
}

void UMRInfotainmentSubsystem::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	// 서버가 소켓을 가리키므로 먼저 닫음.
	Server.Reset();
	ClosedScreens.Reset();
	Screens.Reset();
	Super::Deinitialize();
}

void UMRInfotainmentSubsystem::Open()
{
	// 레벨 이동이나 일시정지와 상관없이 화면과 이어져 있어야 함.
	if (!TickHandle.IsValid()) { TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UMRInfotainmentSubsystem::Tick)); }
}

bool UMRInfotainmentSubsystem::Tick(float DeltaSeconds)
{
	if (!Server && FPlatformTime::Seconds() >= NextTry && !StartServer()) { NextTry = FPlatformTime::Seconds() + 2.0; }
	if (!Server) { return true; }
	Server->Tick();
	for (const INetworkingWebSocket* Closed : ClosedScreens)
	{
		Screens.RemoveAll([Closed](const TUniquePtr<INetworkingWebSocket>& Screen) { return Screen.Get() == Closed; });
		UE_LOG(LogMRInfotainment, Log, TEXT("Touch screen disconnected, %d left"), Screens.Num());
	}
	ClosedScreens.Reset();
	return true;
}

bool UMRInfotainmentSubsystem::StartServer()
{
	if (IsPortFree(Port))
	{
		TUniquePtr<IWebSocketServer> NewServer = FModuleManager::LoadModuleChecked<IWebSocketNetworkingModule>(TEXT("WebSocketNetworking")).CreateServer();
		if (NewServer)
		{
			NewServer->SetFilterConnectionCallback(FWebSocketFilterConnectionCallback::CreateStatic(&FilterScreen));
			// 이 PC에서만 붙을 수 있게 함.
			if (NewServer->Init(Port, FWebSocketClientConnectedCallBack::CreateUObject(this, &UMRInfotainmentSubsystem::AddScreen), TEXT("127.0.0.1")))
			{
				Server = MoveTemp(NewServer);
				bPortWarned = false;
				UE_LOG(LogMRInfotainment, Log, TEXT("Waiting for the touch screen on 127.0.0.1:%d"), Port);
				return true;
			}
		}
	}
	if (!bPortWarned) { UE_LOG(LogMRInfotainment, Warning, TEXT("Port %d is in use, probably by another copy of this app. Close it and the touch screen connects by itself."), Port); }
	bPortWarned = true;
	return false;
}

void UMRInfotainmentSubsystem::AddScreen(INetworkingWebSocket* Socket)
{
	Screens.Emplace(Socket);
	Socket->SetReceiveCallBack(FWebSocketPacketReceivedCallBack::CreateWeakLambda(this, [this, Socket](void* Data, int32 Size)
	{
		bool bUsed = false;
		if (Size <= MaxScreenMessageBytes)
		{
			const FUTF8ToTCHAR Text(static_cast<const ANSICHAR*>(Data), Size);
			bUsed = HandleMessage(FString::ConstructFromPtrSize(Text.Get(), Text.Length()));
		}
		// 바뀐 것이 없어도 화면이 앱의 값과 같아지게 함.
		if (!bUsed) { SendState(*Socket); }
	}));
	Socket->SetSocketClosedCallBack(FWebSocketInfoCallBack::CreateWeakLambda(this, [this, Socket] { ClosedScreens.AddUnique(Socket); }));
	SendState(*Socket);
	UE_LOG(LogMRInfotainment, Log, TEXT("Touch screen connected, %d now"), Screens.Num());
}

void UMRInfotainmentSubsystem::SendState(INetworkingWebSocket& Socket) const
{
	const FTCHARToUTF8 Text(*MakeState());
	Socket.Send(reinterpret_cast<const uint8*>(Text.Get()), Text.Length(), false);
}

FString UMRInfotainmentSubsystem::MakeState() const
{
	return FString::Printf(TEXT("{\"type\":\"ambient\",\"on\":%s,\"color\":\"%s\",\"brightness\":%d}"),
		Ambient.bOn ? TEXT("true") : TEXT("false"), *ToHtmlColor(Ambient.Color), Ambient.Brightness);
}

void UMRInfotainmentSubsystem::SetAmbientLight(FMRAmbientLight NewLight)
{
	NewLight.Brightness = FMath::Clamp(NewLight.Brightness, 0, 100);
	NewLight.Color.A = 255;
	Ambient = NewLight;
	OnAmbientLightChanged.Broadcast();
	for (const TUniquePtr<INetworkingWebSocket>& Screen : Screens) { SendState(*Screen); }
}

bool UMRInfotainmentSubsystem::HandleMessage(const FString& Message)
{
	TSharedPtr<FJsonObject> Json;
	FString Type;
	const auto Refuse = [&Message] { UE_LOG(LogMRInfotainment, Warning, TEXT("Ignored a message from the touch screen: %s"), *Message.Left(200)); return false; };
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Message), Json) || !Json || !Json->TryGetStringField(TEXT("type"), Type) || Type != TEXT("ambient")) { return Refuse(); }

	FMRAmbientLight Light = Ambient;
	const bool bOn = Json->HasField(TEXT("on")), bColor = Json->HasField(TEXT("color")), bBrightness = Json->HasField(TEXT("brightness"));
	FString Color;
	double Brightness = Light.Brightness;
	if (!bOn && !bColor && !bBrightness) { return Refuse(); }
	if (bOn && (!Json->HasTypedField<EJson::Boolean>(TEXT("on")) || !Json->TryGetBoolField(TEXT("on"), Light.bOn))) { return Refuse(); }
	if (bColor && (!Json->HasTypedField<EJson::String>(TEXT("color")) || !Json->TryGetStringField(TEXT("color"), Color) || !ReadHtmlColor(Color, Light.Color))) { return Refuse(); }
	if (bBrightness && (!Json->HasTypedField<EJson::Number>(TEXT("brightness")) || !Json->TryGetNumberField(TEXT("brightness"), Brightness) || !(Brightness >= 0 && Brightness <= 100))) { return Refuse(); }
	Light.Brightness = FMath::RoundToInt32(Brightness);
	SetAmbientLight(Light);

	// 같은 값을 다시 눌러도 사람이 한 동작이므로 남김.
	if (Record)
	{
		const FString Now = ToHtmlColor(Ambient.Color);
		if (bOn) { Record->AddEvent(TEXT("screen"), TEXT("ambient_power"), Ambient.bOn ? 1 : 0, FVector::ZeroVector, FString()); }
		if (bColor) { Record->AddEvent(TEXT("screen"), TEXT("ambient_color"), 0, FVector::ZeroVector, Now); }
		if (bBrightness) { Record->AddEvent(TEXT("screen"), TEXT("ambient_brightness"), Ambient.Brightness, FVector::ZeroVector, FString()); }
	}
	return true;
}

// Copyright GMTCK CX.
// 벅에 단 실제 터치 화면(Web/Infotainment/index.html)과 앱을 WebSocket으로 이음.
// 값은 앱이 가짐. 화면은 누른 것을 보내고, 앱이 정한 값을 돌려받아 표시함.
//   화면 -> 앱  {"type":"ambient","color":"#2F7BFF"}  on, color, brightness 중 누른 것만
//   앱 -> 화면  {"type":"ambient","on":true,"color":"#2F7BFF","brightness":60}
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "MRInfotainmentSubsystem.generated.h"

class INetworkingWebSocket;
class IWebSocketServer;
class UXRRecordSubsystem;

USTRUCT(BlueprintType)
struct FMRAmbientLight
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Infotainment") bool bOn = true;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Infotainment") FColor Color = FColor(47, 123, 255);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="MR|Infotainment", meta=(ClampMin="0", ClampMax="100", ToolTip="Percent")) int32 Brightness = 60;
};

UCLASS(Config=Game, DisplayName="MR Infotainment")
class GMTCK_MR_API UMRInfotainmentSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	// 소켓 형식이 헤더에 없어 생성과 소멸을 cpp에 둠.
	UMRInfotainmentSubsystem();
	UMRInfotainmentSubsystem(FVTableHelper& Helper);
	virtual ~UMRInfotainmentSubsystem();
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** 이 기능을 쓰는 차가 있을 때만 포트를 엶. 여러 번 불러도 됨. */
	void Open();
	bool IsOpen() const { return Server.IsValid(); }
	UFUNCTION(BlueprintPure, Category="MR|Infotainment", meta=(ToolTip="How many touch screens are connected now.")) int32 GetScreenCount() const { return Screens.Num(); }

	UFUNCTION(BlueprintPure, Category="MR|Infotainment") FMRAmbientLight GetAmbientLight() const { return Ambient; }
	UFUNCTION(BlueprintCallable, Category="MR|Infotainment", meta=(ToolTip="Change the ambient light of the car. The touch screen shows the new value.")) void SetAmbientLight(FMRAmbientLight NewLight);
	FSimpleMulticastDelegate OnAmbientLightChanged;

	/** 화면이 보낸 한 줄. 하나라도 잘못되면 아무것도 바꾸지 않고 false. */
	bool HandleMessage(const FString& Message);
	FString MakeState() const;

	/** Web/Infotainment/index.html의 포트와 같아야 함. 8010은 에디터 MCP가 씀. */
	UPROPERTY(Config) int32 Port = 8020;

private:
	bool Tick(float DeltaSeconds);
	bool StartServer();
	void AddScreen(INetworkingWebSocket* Socket);
	void SendState(INetworkingWebSocket& Socket) const;

	UPROPERTY(Transient) TObjectPtr<UXRRecordSubsystem> Record;
	FMRAmbientLight Ambient;
	TUniquePtr<IWebSocketServer> Server;
	TArray<TUniquePtr<INetworkingWebSocket>> Screens;
	/** 알림 안에서 지우면 알림을 부른 소켓이 먼저 사라짐. */
	TArray<INetworkingWebSocket*> ClosedScreens;
	FTSTicker::FDelegateHandle TickHandle;
	double NextTry = 0;
	bool bPortWarned = false;
};

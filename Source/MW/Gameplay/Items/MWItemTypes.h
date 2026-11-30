#pragma once

#include "CoreMinimal.h"
#include "MWItemTypes.generated.h"

UENUM(BlueprintType)
enum class EMWItemId : uint8
{
    // 보유 아이템과 장착 연출 복제에 쓰는 ID다. 번호를 바꾸면 접속 호환 버전도 갱신한다.
    None = 0,
    Booster = 1,
    Hammer = 2,
    MortarLauncher = 3,
    MineLayer = 4,
    GrowPotion = 5
};


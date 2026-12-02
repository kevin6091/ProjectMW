#include "Gameplay/Items/MWItemComponent.h"

#include "Data/MWItemDefinitionData.h"
#include "Gameplay/Items/MWMountedItemPresentation.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"

const UMWItemDefinitionData* UMWItemComponent::GetMountedItemDefinition(EMWItemId ItemId) const
{
    if (ItemId == EMWItemId::Hammer)
    {
        return HammerDefinition;
    }
    if (ItemId == EMWItemId::MortarLauncher)
    {
        return MortarDefinition;
    }
    return ItemId == EMWItemId::Booster ? nullptr : UMWItemDefinitionData::FindById(ItemId);
}

void UMWItemComponent::RemoveMountedVisual()
{
    if (AMWMountedItemPresentation* Visual = MountedVisual.Get())
    {
        Visual->Destroy();
    }
    MountedVisual.Reset();
}

void UMWItemComponent::OnRep_MountedPresentation()
{
    auto* Vehicle = Cast<AMWVehiclePawn>(GetOwner());
    if (!Vehicle || !HasBegunPlay() || GetNetMode() == NM_DedicatedServer)
    {
        return;
    }

    const EMWItemId ItemId = MountedPresentation.ItemId;
    if (ItemId == EMWItemId::Booster)
    {
        if (PresentedMountedItem != ItemId)
        {
            RemoveMountedVisual();
            PresentedMountedItem = ItemId;
            LastPresentedUseEnd = -1.0;
        }
        RefreshBoosterVisual();
        return;
    }
    if (PresentedMountedItem == EMWItemId::Booster)
    {
        // 창별 분리 타이머도 함께 취소해 이전 외형의 콜백이 새 장착에 닿지 않게 한다.
        RemoveBoosterVisual();
    }
    const double UseEnd = MountedPresentation.UseEndsAt;
    const bool bNewEquip = UseEnd < 0.0;
    if (ItemId != PresentedMountedItem || (bNewEquip && LastPresentedUseEnd >= 0.0))
    {
        RemoveMountedVisual();
        LastPresentedUseEnd = -1.0;
        PresentedMountedItem = ItemId;
    }

    if (ItemId == EMWItemId::None || (!bNewEquip && UseEnd == LastPresentedUseEnd))
    {
        return;
    }
    const bool bHasUsesRemaining = MountedPresentation.UsesRemaining > 0;
    const bool bUseInProgress = UseEnd > GetServerTime();
    if (!bUseInProgress && !bHasUsesRemaining)
    {
        RemoveMountedVisual();
        return;
    }
    if (!MountedVisual.IsValid())
    {
        if (const UMWItemDefinitionData* Definition = GetMountedItemDefinition(ItemId))
        {
            MountedVisual = AMWMountedItemPresentation::Equip(*Vehicle, *Definition, bNewEquip);
        }
    }
    if (bUseInProgress)
    {
        LastPresentedUseEnd = UseEnd;
        if (AMWMountedItemPresentation* Visual = MountedVisual.Get())
        {
            const FTransform Launch(MountedPresentation.LaunchRotation, MountedPresentation.LaunchLocation);
            Visual->PlayUse(!bHasUsesRemaining, Launch);
        }
    }
}

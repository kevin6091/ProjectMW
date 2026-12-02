#include "System/MWAssetManager.h"
#include "Data/MWAssetData.h"
#if WITH_EDITOR
#include "Data/MWItemDefinitionData.h"
#include "Gameplay/Items/MWCoursePickupSettings.h"
#include "Gameplay/Construction/MWCourseHazard.h"
#include "Gameplay/Items/MWPlacedMine.h"
#include "Gameplay/Items/MWMountedItemPresentation.h"
#include "UI/Gameplay/MWArrivalScreen.h"

void UMWAssetManager::ModifyCook(TConstArrayView<const ITargetPlatform*> TargetPlatforms,
    TArray<FName>& PackagesToCook, TArray<FName>& PackagesToNeverCook)
{
    Super::ModifyCook(TargetPlatforms, PackagesToCook, PackagesToNeverCook);
    // 로딩 WBP는 설정의 소프트 참조로 읽으므로 설정이 가리키는 패키지를 쿠킹 목록에 넣는다.
    const FName Package = GetDefault<UMWArrivalScreen>()->GetLoadingPackage();
    if (!Package.IsNone()) PackagesToCook.AddUnique(Package);

    // 코스 상자의 소프트 메시도 설정에서 읽으므로 지정한 패키지만 쿠킹 대상에 추가한다.
    const auto& Pickups = *GetDefault<UMWCoursePickupSettings>();
    for (const FMWPickupVisualPart* Part : {&Pickups.Body, &Pickups.Lid, &Pickups.Handle})
    {
        const FName MeshPackage = Part->Mesh.ToSoftObjectPath().GetLongPackageFName();
        if (!MeshPackage.IsNone()) PackagesToCook.AddUnique(MeshPackage);
    }
    const auto AddPackage = [&PackagesToCook](FSoftObjectPath Path)
    {
        Path.FixupCoreRedirects();
        const FName Name = Path.GetLongPackageFName();
        if (!Name.IsNone()) PackagesToCook.AddUnique(Name);
    };
    AddPackage(Pickups.CollectSound.ToSoftObjectPath());
    for (const auto& Hazard : GetDefault<UMWCourseHazardSettings>()->Hazards)
    {
        AddPackage(Hazard.Visual.ToSoftObjectPath());
        AddPackage(Hazard.HitReaction.ToSoftObjectPath());
        for (const auto& Sound : Hazard.HitSounds) AddPackage(Sound.ToSoftObjectPath());
    }
    const auto* Mine = GetDefault<AMWPlacedMine>();
    AddPackage(Mine->MineVisualClass.ToSoftObjectPath());
    AddPackage(Mine->ExplosionEffect.ToSoftObjectPath());
    AddPackage(Mine->ArmedSound.ToSoftObjectPath());
    AddPackage(Mine->ExplosionSound.ToSoftObjectPath());
    const auto* Mount = GetDefault<AMWMountedItemPresentation>();
    AddPackage(Mount->AttachSound.ToSoftObjectPath());
    AddPackage(Mount->DetachSound.ToSoftObjectPath());
    for (const TSoftObjectPtr<UMWAssetData>& Reference : StartupAssetDataAdditions)
    {
        AddPackage(Reference.ToSoftObjectPath());
        if (const UMWAssetData* Catalog = Reference.LoadSynchronous())
        {
            for (const FMWAssetEntry& Entry : Catalog->GetEntries())
            {
                AddPackage(Entry.Asset.ToSoftObjectPath());
                if (const auto* Item = Cast<UMWItemDefinitionData>(Entry.Asset.LoadSynchronous()))
                {
                    const auto& Art = Item->Presentation;
                    for (const FSoftObjectPath& Path : {Item->Icon.ToSoftObjectPath(), Art.VisualClass.ToSoftObjectPath(),
                        Art.Attach.ToSoftObjectPath(), Art.Use.ToSoftObjectPath(), Art.Loop.ToSoftObjectPath(),
                        Art.Detach.ToSoftObjectPath(), Art.UseSound.ToSoftObjectPath(), Art.ImpactSound.ToSoftObjectPath(),
                        Art.LoopSound.ToSoftObjectPath(), Art.ExhaustMesh.ToSoftObjectPath()})
                    {
                        AddPackage(Path);
                    }
                }
            }
        }
    }
}
#endif

#include "Engine/Engine.h"
#include "Engine/StreamableManager.h"
#include "Misc/PackageName.h"
#include "MWGameplayTags.h"
#include "UObject/StrongObjectPtr.h"

// 에셋 목록과 파일 불러오기에서 생긴 문제를 따로 찾을 수 있도록 로그 분류를 만듭니다.
DEFINE_LOG_CATEGORY_STATIC(LogMWAssets, Log, All);

UMWAssetManager& UMWAssetManager::Get()
{
	// 임의로 새 관리자를 만들지 않고, 엔진 설정으로 생성된 관리자를 사용합니다.
	UMWAssetManager* Manager = Cast<UMWAssetManager>(UAssetManager::GetIfInitialized());
	checkf(Manager, TEXT("Configure AssetManagerClassName=/Script/MW.MWAssetManager before requesting MW assets."));
	return *Manager;
}

void UMWAssetManager::StartInitialLoading()
{
	Super::StartInitialLoading();
	TArray<UMWAssetData*> Additions;
	for (const TSoftObjectPtr<UMWAssetData>& Reference : StartupAssetDataAdditions)
	{
		if (UMWAssetData* Addition = Reference.LoadSynchronous())
		{
			Additions.Add(Addition);
		}
		else
		{
			UE_LOG(LogMWAssets, Error, TEXT("Could not load supplemental catalog '%s'."), *Reference.ToString());
		}
	}
	UMWAssetData* Catalog = nullptr;
	TArray<FText> Errors;
	if (!StartupAssetDataOverride.IsNull())
	{
		const FSoftObjectPath OverridePath = StartupAssetDataOverride.ToSoftObjectPath();
		if (FPackageName::DoesPackageExist(OverridePath.GetLongPackageName()))
		{
			Catalog = StartupAssetDataOverride.LoadSynchronous();
		}
		if (!InitializeCatalog(Catalog, Errors, Additions))
		{
			UE_LOG(LogMWAssets, Warning, TEXT("Optional catalog '%s' is unavailable; using StartupAssetData."), *OverridePath.ToString());
			for (const FText& Error : Errors) UE_LOG(LogMWAssets, Warning, TEXT("%s"), *Error.ToString());
			Catalog = nullptr;
			Errors.Reset();
		}
	}

	if (!Catalog)
	{
		if (StartupAssetData.IsNull())
		{
			UE_LOG(LogMWAssets, Display, TEXT("MW AssetManager ready; StartupAssetData is not configured yet."));
			return;
		}
		Catalog = StartupAssetData.LoadSynchronous();
		if (!InitializeCatalog(Catalog, Errors, Additions))
		{
			for (const FText& Error : Errors) UE_LOG(LogMWAssets, Error, TEXT("%s"), *Error.ToString());
			return;
		}
	}
	if (!LoadAssetsByLabelSynchronous(MWGameplayTags::AssetLabel_Preload))
	{
		UE_LOG(LogMWAssets, Error, TEXT("MW startup preload failed for %s."), *Catalog->GetPathName());
	}
	UE_LOG(LogMWAssets, Display, TEXT("Loaded MW catalog '%s' with %d supplemental catalogs."),
		*Catalog->GetPathName(), Additions.Num());
}

bool UMWAssetManager::InitializeCatalog(UMWAssetData* Catalog, TArray<FText>& OutErrors,
	TConstArrayView<UMWAssetData*> Additions)
{
	check(IsInGameThread());
	// 새 목록의 검사가 끝나기 전에는 현재 목록이나 보관 중인 에셋을 건드리지 않습니다.
	if (!::IsValid(Catalog))
	{
		OutErrors.Add(FText::FromString(TEXT("Asset catalog is null or could not be loaded.")));
		return false;
	}
	// 원본 데이터와 별개로 조회에 쓸 경로와 분류를 먼저 완성한 뒤, 한 번에 교체합니다.
	TMap<FGameplayTag, FSoftObjectPath> NewPaths;
	TMap<FGameplayTag, TArray<FGameplayTag>> NewLabels;
	const auto IndexCatalog = [&](const UMWAssetData& Source)
	{
		if (!Source.ValidateCatalog(OutErrors)) return false;
		for (const FMWAssetEntry& Entry : Source.GetEntries())
		{
			if (NewPaths.Contains(Entry.AssetId))
			{
				OutErrors.Add(FText::FromString(FString::Printf(TEXT("Duplicate AssetId '%s' in catalog '%s'."),
					*Entry.AssetId.ToString(), *Source.GetPathName())));
				return false;
			}
			NewPaths.Add(Entry.AssetId, Entry.Asset.ToSoftObjectPath());
			for (const FGameplayTag Label : Entry.Labels)
			{
				NewLabels.FindOrAdd(Label).Add(Entry.AssetId);
			}
		}
		return true;
	};
	if (!IndexCatalog(*Catalog)) return false;
	for (const UMWAssetData* Addition : Additions)
	{
		if (!::IsValid(Addition))
		{
			OutErrors.Add(FText::FromString(TEXT("Supplemental asset catalog is null.")));
			return false;
		}
		if (!IndexCatalog(*Addition)) return false;
	}
	// 이 구간에서는 파일 불러오기나 그에 따른 외부 호출 없이 새 목록을 적용합니다.
	// 적용 후 에디터에서 원본 목록을 수정했다면 InitializeCatalog를 다시 호출해야 합니다.
	LoadedAssets.Reset();
	AssetData = Catalog;
	AssetPaths = MoveTemp(NewPaths);
	LabelAssetIds = MoveTemp(NewLabels);
	++CatalogGeneration;
	return true;
}

FSoftObjectPath UMWAssetManager::FindAssetPath(const FGameplayTag AssetId) const
{
	check(IsInGameThread());
	const FSoftObjectPath* Path = AssetPaths.Find(AssetId);
	return Path ? *Path : FSoftObjectPath();
}

UObject* UMWAssetManager::FindLoadedAsset(const FGameplayTag AssetId) const
{
	check(IsInGameThread());
	const TObjectPtr<UObject>* Asset = LoadedAssets.Find(AssetId);
	return Asset ? Asset->Get() : nullptr;
}

UObject* UMWAssetManager::LoadAssetSynchronous(const FGameplayTag AssetId)
{
	check(IsInGameThread());
	if (UObject* Existing = FindLoadedAsset(AssetId)) return Existing;
	const FSoftObjectPath Path = FindAssetPath(AssetId);
	// 불러오기가 끝났을 때도 같은 목록을 쓰고 있는지 확인하기 위해 현재 번호를 기억합니다.
	const uint64 LoadGeneration = CatalogGeneration;
	if (!Path.IsValid())
	{
		UE_LOG(LogMWAssets, Warning, TEXT("Asset ID '%s' is not in the initialized catalog."), *AssetId.ToString());
		return nullptr;
	}
	// 이미 메모리에 있는 객체를 먼저 사용하고, 없을 때만 파일에서 불러옵니다.
	UObject* Asset = Path.ResolveObject();
	if (!Asset) Asset = GetStreamableManager().LoadSynchronous(Path, false);
	// 파일을 불러오는 중 객체 초기화 코드가 목록을 교체할 수 있습니다.
	// 시작할 때와 목록 번호가 다르면 이전 목록의 결과를 새 보관 목록에 넣지 않습니다.
	if (LoadGeneration != CatalogGeneration)
	{
		UE_LOG(LogMWAssets, Warning, TEXT("Catalog changed while loading '%s'; result was not cached."), *AssetId.ToString());
		return nullptr;
	}
	if (!Asset)
	{
		UE_LOG(LogMWAssets, Error, TEXT("Failed to load '%s' from '%s'."), *AssetId.ToString(), *Path.ToString());
		return nullptr;
	}
	// 관리자가 참조를 유지해서, 사용 중인 객체가 언리얼의 메모리 정리로 사라지지 않게 합니다.
	LoadedAssets.Add(AssetId, Asset);
	return Asset;
}

bool UMWAssetManager::LoadAssetsByLabelSynchronous(const FGameplayTag Label)
{
	check(IsInGameThread());
	if (!HasCatalog() || !Label.IsValid()) return false;
	// 파일 불러오기 중 객체 초기화 함수가 호출되어 원본 조회 목록이 교체될 수 있습니다.
	// 교체 전 목록의 주소를 계속 쓰지 않도록, 필요한 ID들을 별도 배열에 복사합니다.
	const TArray<FGameplayTag> Ids = LabelAssetIds.FindRef(Label);
	const uint64 LoadGeneration = CatalogGeneration;
	// 전체가 성공할 때까지 결과를 임시로 모읍니다. 임시 객체도 참조를 유지해 메모리 정리에서 보호합니다.
	TArray<TPair<FGameplayTag, TStrongObjectPtr<UObject>>> Pending;
	for (const FGameplayTag Id : Ids)
	{
		if (FindLoadedAsset(Id)) continue;
		const FSoftObjectPath Path = FindAssetPath(Id);
		UObject* Asset = Path.ResolveObject();
		if (!Asset) Asset = GetStreamableManager().LoadSynchronous(Path, false);
		if (LoadGeneration != CatalogGeneration)
		{
			UE_LOG(LogMWAssets, Warning, TEXT("Catalog changed while loading label '%s'; pending results were discarded."), *Label.ToString());
			return false;
		}
		if (!Asset)
		{
			UE_LOG(LogMWAssets, Error, TEXT("Label '%s': failed to load '%s' from '%s'."),
				*Label.ToString(), *Id.ToString(), *Path.ToString());
			// 하나라도 실패하면 이번 묶음은 기존 보관 목록에 추가하지 않습니다.
			return false;
		}
		Pending.Emplace(Id, TStrongObjectPtr<UObject>(Asset));
	}
	// 모든 파일의 성공을 확인한 뒤에만 관리자 보관 목록에 반영합니다.
	for (const auto& Entry : Pending) LoadedAssets.Add(Entry.Key, Entry.Value.Get());
	return true;
}

void UMWAssetManager::ReleaseAsset(const FGameplayTag AssetId)
{
	check(IsInGameThread());
	LoadedAssets.Remove(AssetId);
}

void UMWAssetManager::ReleaseAllAssets()
{
	check(IsInGameThread());
	// 관리자의 참조만 지웁니다. 다른 코드나 엔진이 사용 중인 객체는 남아 있을 수 있습니다.
	LoadedAssets.Reset();
}

TArray<FGameplayTag> UMWAssetManager::GetAssetIdsUnderRoot(FGameplayTag Root) const
{
	check(IsInGameThread());

	TArray<FGameplayTag> Result;
	if (!HasCatalog() || !Root.IsValid())
	{
		return Result;
	}

	const bool bUsingOverride = AssetData == StartupAssetDataOverride.Get();
	for (const auto& Pair : AssetPaths)
	{
		if (Pair.Key != Root && Pair.Key.MatchesTag(Root) &&
			(!bUsingOverride || !UnlistedOverrideAssetIds.Contains(Pair.Key.GetTagName())))
		{
			Result.Add(Pair.Key);
		}
	}

	Result.Sort([](const FGameplayTag& A, const FGameplayTag& B)
	{
		return A.ToString() < B.ToString();
	});
	return Result;
}

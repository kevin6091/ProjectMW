#include "UI/Gameplay/MWWinnerVehicleShowcase.h"

#include "Blueprint/SlateBlueprintLibrary.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/Image.h"
#include "Components/PointLightComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/SCS_Node.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#include "Engine/TextureRenderTarget2D.h"
#include "GameFramework/PlayerController.h"
#include "Gameplay/Vehicle/MWVehiclePawn.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "SceneView.h"

namespace
{
    struct FTemplateAttachment
    {
        const USceneComponent* Parent = nullptr;
        FName Socket;
    };

    const USceneComponent* ResolveTemplateParent(const USCS_Node& Node, UBlueprintGeneratedClass& BlueprintClass,
        TConstArrayView<const UBlueprintGeneratedClass*> Hierarchy)
    {
        const FName ParentName = Node.ParentComponentOrVariableName;
        if (ParentName.IsNone()) return nullptr;

        if (Node.bIsParentComponentNative)
        {
            const auto* Defaults = BlueprintClass.GetDefaultObject<AActor>();
            if (!Defaults) return nullptr;

            for (const UActorComponent* Component : Defaults->GetComponents())
            {
                const auto* SceneComponent = Cast<USceneComponent>(Component);
                if (SceneComponent && SceneComponent->GetFName() == ParentName) return SceneComponent;
            }
            return nullptr;
        }

        for (const UBlueprintGeneratedClass* Class : Hierarchy)
        {
            const USimpleConstructionScript* Script = Class->SimpleConstructionScript;
            if (!Script || Class->GetFName() != Node.ParentComponentOwnerClassName) continue;

            for (const USCS_Node* ParentNode : Script->GetAllNodes())
            {
                if (ParentNode->GetVariableName() == ParentName)
                {
                    return Cast<USceneComponent>(ParentNode->GetActualComponentTemplate(&BlueprintClass));
                }
            }
        }
        return nullptr;
    }

    TMap<const USceneComponent*, FTemplateAttachment> ReadTemplateAttachments(UClass& VehicleClass)
    {
        TMap<const USceneComponent*, FTemplateAttachment> Attachments;
        auto* BlueprintClass = Cast<UBlueprintGeneratedClass>(&VehicleClass);
        if (!BlueprintClass) return Attachments;

        TArray<const UBlueprintGeneratedClass*> Hierarchy;
        UBlueprintGeneratedClass::GetGeneratedClassesHierarchy(BlueprintClass, Hierarchy);
        for (const UBlueprintGeneratedClass* Class : Hierarchy)
        {
            const USimpleConstructionScript* Script = Class->SimpleConstructionScript;
            if (!Script) continue;
            for (USCS_Node* Node : Script->GetAllNodes())
            {
                auto* Component = Cast<USceneComponent>(Node->GetActualComponentTemplate(BlueprintClass));
                if (!Component) continue;
                const USCS_Node* ParentNode = Script->FindParentNode(Node);
                const auto* Parent = ParentNode
                    ? Cast<USceneComponent>(ParentNode->GetActualComponentTemplate(BlueprintClass))
                    : ResolveTemplateParent(*Node, *BlueprintClass, Hierarchy);
                Attachments.Add(Component, {Parent, Node->AttachToName});
            }
        }
        return Attachments;
    }

    FTransform GetTemplateSocket(const USceneComponent& Parent, FName Socket)
    {
        if (Socket.IsNone()) return FTransform::Identity;
        if (const auto* Skeletal = Cast<USkeletalMeshComponent>(&Parent))
        {
            const USkeletalMesh* Mesh = Skeletal->GetSkeletalMeshAsset();
            if (!Mesh) return FTransform::Identity;
            const USkeletalMeshSocket* MeshSocket = Mesh->FindSocket(Socket);
            const FReferenceSkeleton& Skeleton = Mesh->GetRefSkeleton();
            FTransform Transform = MeshSocket ? MeshSocket->GetSocketLocalTransform() : FTransform::Identity;
            for (int32 Index = Skeleton.FindBoneIndex(MeshSocket ? MeshSocket->BoneName : Socket);
                Index != INDEX_NONE; Index = Skeleton.GetParentIndex(Index))
            {
                Transform = Transform * Skeleton.GetRefBonePose()[Index];
            }
            return Transform;
        }
        return Parent.GetSocketTransform(Socket, RTS_Component);
    }

    FTransform GetTemplatePose(const USceneComponent& Part,
        const TMap<const USceneComponent*, FTemplateAttachment>& Attachments)
    {
        FTransform Pose = Part.GetRelativeTransform();
        const USceneComponent* Current = &Part;
        // SCS의 BP 부모와 네이티브 AttachParent는 같은 상대 변환 체인으로 합성한다.
        for (const auto* Link = Attachments.Find(Current); Current; Link = Attachments.Find(Current))
        {
            const FTemplateAttachment Attachment = Link && Link->Parent ? *Link
                : FTemplateAttachment{ Current->GetAttachParent(), Current->GetAttachSocketName() };
            Current = Attachment.Parent;
            if (Current) Pose = Pose * GetTemplateSocket(*Current, Attachment.Socket) * Current->GetRelativeTransform();
        }
        return Pose;
    }
}

bool FMWWinnerVehicleShot::IsValid() const
{
    if (Keys.Num() < 2 || !FMath::IsNearlyZero(Keys[0].Time) || !FMath::IsNearlyEqual(Keys.Last().Time, 1.f)
        || !FMath::IsFinite(LeadSeconds) || LeadSeconds <= 0.f)
    {
        return false;
    }
    float Previous = -1.f;
    for (const FMWWinnerVehicleKey& Key : Keys)
    {
        if (!FMath::IsFinite(Key.Time) || Key.Time <= Previous || !FMath::IsFinite(Key.WidthFraction)
            || Key.WidthFraction <= UE_SMALL_NUMBER || Key.ScreenAnchor.ContainsNaN() || Key.ViewRotation.ContainsNaN())
        {
            return false;
        }
        Previous = Key.Time;
    }
    return true;
}

AMWWinnerVehicleShowcase::AMWWinnerVehicleShowcase()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot")));
    SetActorEnableCollision(false);
    SetActorHiddenInGame(true);
    PrimaryActorTick.bCanEverTick = false;
}

bool AMWWinnerVehicleShowcase::Initialize(APlayerController& Controller, AMWVehiclePawn* Vehicle,
    TSubclassOf<AMWVehiclePawn> VehicleClass)
{
    if (!Controller.IsLocalController() || Controller.GetWorld() != GetWorld()) return false;
    if (VehicleClass)
    {
        // 창마다 승자 Pawn의 유무와 바퀴 자세가 달라질 수 있다. 같은 차종의 기준 자세로 투영 크기를 계산한다.
        const auto Attachments = ReadTemplateAttachments(*VehicleClass.Get());
        TArray<const UMeshComponent*> Templates;
        AActor::GetActorClassDefaultComponents(VehicleClass, Templates);
        for (const UMeshComponent* Template : Templates)
        {
            if (Template->IsVisible() && !Template->bHiddenInGame)
                AddVisual(*Template, GetTemplatePose(*Template, Attachments), nullptr);
        }
    }
    if (!ModelBounds.IsValid && Vehicle && Vehicle->GetWorld() == GetWorld())
    {
        const FTransform RacerTransform = Vehicle->GetActorTransform();
        TInlineComponentArray<UMeshComponent*> Meshes(Vehicle);
        for (UMeshComponent* Source : Meshes)
        {
            if (!Source->IsVisible() || Source->bHiddenInGame) continue;
            AddVisual(*Source, Source->GetComponentTransform().GetRelativeTransform(RacerTransform),
                Cast<USkeletalMeshComponent>(Source));
        }
    }
    if (!ModelBounds.IsValid || ModelBounds.GetExtent().IsNearlyZero()) return false;

    Viewer = &Controller;
    if (Vehicle && !Controller.HiddenActors.Contains(Vehicle))
    {
        // 시상 중 이 뷰에서만 실제 경주차를 감춘다. 차량의 게임 상태는 계속 서버가 소유한다.
        Controller.HiddenActors.Add(Vehicle);
        RacerHiddenByShowcase = Vehicle;
    }
    return true;
}

void AMWWinnerVehicleShowcase::AddVisual(const UMeshComponent& Source, const FTransform& Part,
    USkeletalMeshComponent* LiveSkeletal)
{
    UMeshComponent* Visual = nullptr;
    if (const auto* Static = Cast<UStaticMeshComponent>(&Source); Static && Static->GetStaticMesh())
    {
        auto* Copy = NewObject<UStaticMeshComponent>(this);
        Copy->SetStaticMesh(Static->GetStaticMesh());
        Visual = Copy;
    }
    else if (const auto* Skeletal = Cast<USkeletalMeshComponent>(&Source); Skeletal && Skeletal->GetSkeletalMeshAsset())
    {
        auto* Copy = NewObject<UPoseableMeshComponent>(this);
        Copy->SetSkinnedAssetAndUpdate(Skeletal->GetSkeletalMeshAsset());
        Visual = Copy;
    }
    if (!Visual) return;
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetGenerateOverlapEvents(false);
    Visual->SetCanEverAffectNavigation(false);
    Visual->SetCastShadow(false);
    // 카메라 앞 보조광은 시상 복제본에만 닿는다. 코스 조명 채널도 그대로 받는다.
    Visual->SetLightingChannels(true, false, true);
    for (int32 Index = 0; Index < Source.GetNumMaterials(); ++Index) Visual->SetMaterial(Index, Source.GetMaterial(Index));
    Visual->SetupAttachment(GetRootComponent());
    Visual->SetRelativeTransform(Part);
    AddInstanceComponent(Visual);
    Visual->RegisterComponent();
    if (LiveSkeletal) CastChecked<UPoseableMeshComponent>(Visual)->CopyPoseFromSkeletalComponent(LiveSkeletal);
    ModelBounds += Visual->CalcBounds(Part).GetBox();
}

void AMWWinnerVehicleShowcase::PrepareMotion(const FMWWinnerVehicleShot& Shot)
{
    ScreenMotion.Points.Reserve(Shot.Keys.Num());
    MotionRotations.Reserve(Shot.Keys.Num());
    for (const FMWWinnerVehicleKey& Key : Shot.Keys)
    {
        const FVector Value(Key.ScreenAnchor.X, Key.ScreenAnchor.Y, Key.WidthFraction);
        ScreenMotion.Points.Emplace(Key.Time, Value, FVector::ZeroVector, FVector::ZeroVector, CIM_CurveAuto);
        FQuat Rotation = Key.ViewRotation.Quaternion();
        if (!MotionRotations.IsEmpty() && (MotionRotations.Last() | Rotation) < 0.)
        {
            Rotation = Rotation * -1.;
        }
        MotionRotations.Add(Rotation);
    }
    // 중간 키마다 속도가 0이 되면 차가 공중에서 멈칫한다. 출발과 정착만 부드럽게 닫는다.
    ScreenMotion.AutoSetTangents();
    MotionControls = MotionRotations;
    for (int32 Index = 1; Index < MotionRotations.Num() - 1; ++Index)
    {
        FQuat::CalcTangents(MotionRotations[Index - 1], MotionRotations[Index], MotionRotations[Index + 1],
            0., MotionControls[Index]);
    }
}

bool AMWWinnerVehicleShowcase::Present(const FMWWinnerVehicleShot& Shot, float Alpha, UImage* Overlay)
{
    APlayerController* Controller = Viewer.Get();
    if (!Controller || !Controller->PlayerCameraManager) return false;
    const ULocalPlayer* Player = Controller->GetLocalPlayer();
    FSceneViewProjectionData Projection;
    if (!Player || !Player->ViewportClient || !Player->ViewportClient->Viewport
        || !Player->GetProjectionData(Player->ViewportClient->Viewport, Projection)) return false;
    const FIntRect Rect = Projection.GetConstrainedViewRect();
    if (Rect.IsEmpty()) return false;

    if (ScreenMotion.Points.IsEmpty()) PrepareMotion(Shot);
    const int32 NextIndex = Shot.Keys.IndexOfByPredicate([Alpha](const FMWWinnerVehicleKey& Key) { return Key.Time >= Alpha; });
    const int32 End = FMath::Clamp(NextIndex == INDEX_NONE ? Shot.Keys.Num() - 1 : NextIndex, 1, Shot.Keys.Num() - 1);
    const FMWWinnerVehicleKey& From = Shot.Keys[End - 1];
    const FMWWinnerVehicleKey& To = Shot.Keys[End];
    const float Amount = FMath::Clamp((Alpha - From.Time) / (To.Time - From.Time), 0.f, 1.f);
    const FVector Motion = ScreenMotion.Eval(Alpha);
    const FVector2D Anchor(Motion.X, Motion.Y);
    // 시상차는 레터박스를 제외한 카메라 영상에 정렬한다. 창 전체 픽셀은 여기서 기준점이 아니다.
    const FVector2D Position(Rect.Min.X + Anchor.X * Rect.Width(), Rect.Min.Y + Anchor.Y * Rect.Height());
    FVector RayOrigin, RayDirection;
    FSceneView::DeprojectScreenToWorld(Position, Rect, Projection.ComputeViewProjectionMatrix().InverseFast(), RayOrigin, RayDirection);

    const auto& View = Controller->PlayerCameraManager->GetCameraCacheView();
    const FQuat ShotRotation = FQuat::Squad(MotionRotations[End - 1], MotionControls[End - 1],
        MotionRotations[End], MotionControls[End], Amount).GetNormalized();
    const FQuat Rotation = View.Rotation.Quaternion() * ShotRotation;
    const double ProjectedWidth = FMath::Clamp<double>(Motion.Z, FMath::Min(From.WidthFraction, To.WidthFraction),
        FMath::Max(From.WidthFraction, To.WidthFraction));
    const double ProjectionScale = Projection.ProjectionMatrix.M[0][0];
    const double Facing = FVector::DotProduct(RayDirection, View.Rotation.Vector());
    if (ProjectionScale <= UE_SMALL_NUMBER || Facing <= UE_SMALL_NUMBER) return false;
    // 외형의 원래 크기를 유지하고 카메라까지의 거리를 바꿔 화면에서 다가오게 한다.
    const double Distance = ModelBounds.GetExtent().Size() * ProjectionScale / (ProjectedWidth * Facing);
    const FVector Center = Projection.ViewOrigin + RayDirection * Distance;
    SetActorLocationAndRotation(Center - Rotation.RotateVector(ModelBounds.GetCenter()), Rotation);
    SetActorHiddenInGame(false);
    auto* Material = Overlay ? Cast<UMaterialInterface>(Overlay->GetBrush().GetResourceObject()) : nullptr;
    if (Material && CaptureForeground(*Overlay, *Material, Projection, Shot, Anchor, ProjectedWidth, Alpha))
    {
        Controller->HiddenActors.AddUnique(this);
        if (UNiagaraComponent* Trail = ActiveTrail.Get(); Trail && Trail->IsActive()) Trail->Deactivate();
    }
    else
    {
        Controller->HiddenActors.RemoveSingle(this);
        if (UImage* Image = ForegroundImage.Get()) Image->SetRenderOpacity(0.f);
        UpdateTrail(Shot, Alpha);
    }
    return true;
}

bool AMWWinnerVehicleShowcase::CaptureForeground(UImage& Overlay, UMaterialInterface& Material,
    const FSceneViewProjectionData& Projection, const FMWWinnerVehicleShot& Shot, const FVector2D& Anchor,
    double SizeFraction, float Alpha)
{
    const FGeometry& Layout = Overlay.GetCachedGeometry();
    if (Layout.GetLocalSize().X <= 0.f || Layout.GetLocalSize().Y <= 0.f || Shot.ForegroundMaxWidth <= 0)
    {
        return false;
    }

    FVector2D Min, Max, ViewportUnits;
    USlateBlueprintLibrary::LocalToViewport(&Overlay, Layout, FVector2D::ZeroVector, Min, ViewportUnits);
    USlateBlueprintLibrary::LocalToViewport(&Overlay, Layout, Layout.GetLocalSize(), Max, ViewportUnits);
    const FVector2D DisplaySize = Max - Min;
    const FIntRect View = Projection.GetConstrainedViewRect();
    if (DisplaySize.X <= 0.f || DisplaySize.Y <= 0.f
        || Max.X <= View.Min.X || Min.X >= View.Max.X || Max.Y <= View.Min.Y || Min.Y >= View.Max.Y)
    {
        return false;
    }

    const APlayerCameraManager* Camera = Viewer->PlayerCameraManager;
    const FVector ModelCenter = GetActorTransform().TransformPositionNoScale(ModelBounds.GetCenter());
    const double ModelRadius = ModelBounds.GetExtent().Size();
    const FVector FillOffset = Shot.ForegroundFillOffset * ModelRadius;
    if (!ForegroundCapture)
    {
        ForegroundMaterial = UMaterialInstanceDynamic::Create(&Material, this);
        if (!ForegroundMaterial) return false;
        ForegroundTarget = NewObject<UTextureRenderTarget2D>(this);
        ForegroundTarget->ClearColor = FLinearColor::Transparent;
        ForegroundTarget->RenderTargetFormat = RTF_RGBA16f;
        ForegroundTarget->bAutoGenerateMips = false;

        // 카메라 전체를 다시 그리지 않는다. 시상 차량의 메시만 작은 투명 버퍼에 캡처한다.
        ForegroundCapture = NewObject<USceneCaptureComponent2D>(this);
        ForegroundCapture->bCaptureEveryFrame = false;
        ForegroundCapture->bCaptureOnMovement = false;
        ForegroundCapture->bUseCustomProjectionMatrix = true;
        ForegroundCapture->CaptureSource = SCS_SceneColorSceneDepth;
        ForegroundCapture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
        ForegroundCapture->ShowFlags.SetAtmosphere(false);
        ForegroundCapture->ShowFlags.SetFog(false);
        ForegroundCapture->ShowFlags.SetVolumetricFog(false);
        ForegroundCapture->ShowFlags.SetMotionBlur(false);
        ForegroundCapture->ShowFlags.SetAntiAliasing(false);
        ForegroundCapture->ShowFlags.SetDynamicShadows(false);
        ForegroundCapture->ShowFlags.SetEyeAdaptation(false);
        TInlineComponentArray<UMeshComponent*> Parts(this);
        for (UMeshComponent* Part : Parts) ForegroundCapture->ShowOnlyComponent(Part);
        ForegroundCapture->TextureTarget = ForegroundTarget;
        AddInstanceComponent(ForegroundCapture);
        ForegroundCapture->RegisterComponent();
        ForegroundImage = &Overlay;
        AuthoredForegroundMaterial = &Material;
        Overlay.SetBrushFromMaterial(ForegroundMaterial);

        if (FMath::IsFinite(Shot.ForegroundFillLux) && Shot.ForegroundFillLux > 0.f
            && !FillOffset.ContainsNaN() && !FillOffset.IsNearlyZero())
        {
            ForegroundFill = NewObject<UPointLightComponent>(this);
            ForegroundFill->SetMobility(EComponentMobility::Movable);
            ForegroundFill->SetCastShadows(false);
            ForegroundFill->SetLightingChannels(false, false, true);
            ForegroundFill->SetIntensityUnits(ELightUnits::Candelas);
            // 모델 반경에 따라 거리도 맞추고 역제곱 감쇠를 보정해 차종마다 비슷한 조도를 준다.
            const double LightDistance = FillOffset.Size();
            const double LightDistanceMeters = LightDistance / 100.;
            ForegroundFill->SetIntensity(Shot.ForegroundFillLux * FMath::Square(LightDistanceMeters));
            ForegroundFill->SetAttenuationRadius(LightDistance + ModelRadius * 2.);
            AddInstanceComponent(ForegroundFill);
            ForegroundFill->RegisterComponent();
        }
    }

    const double ResolutionScale = FMath::Min(1., Shot.ForegroundMaxWidth / DisplaySize.X);
    const int32 Width = FMath::Max(1, FMath::RoundToInt(DisplaySize.X * ResolutionScale));
    const int32 Height = FMath::Max(1, FMath::RoundToInt(DisplaySize.Y * ResolutionScale));
    if (ForegroundTarget->SizeX != Width || ForegroundTarget->SizeY != Height)
    {
        ForegroundTarget->InitAutoFormat(Width, Height);
        ForegroundMaterial->SetTextureParameterValue(TEXT("ShowcaseTexture"), ForegroundTarget);
    }

    const FVector2D ViewSize(View.Width(), View.Height());
    const FVector2D ViewMin(View.Min.X, View.Min.Y);
    const FVector2D ClipCenter = ((Min + Max) * .5 - ViewMin) / ViewSize * 2. - FVector2D::UnitVector;
    const FVector2D CropScale = ViewSize / DisplaySize;
    FMatrix Crop = FMatrix::Identity;
    Crop.M[0][0] = CropScale.X;
    Crop.M[1][1] = CropScale.Y;
    Crop.M[3][0] = -ClipCenter.X * CropScale.X;
    Crop.M[3][1] = ClipCenter.Y * CropScale.Y;
    ForegroundCapture->CustomProjectionMatrix = Projection.ProjectionMatrix * Crop;
    const FRotator CameraRotation = Camera->GetCameraRotation();
    ForegroundCapture->SetWorldLocationAndRotation(Projection.ViewOrigin, CameraRotation);
    if (ForegroundFill)
    {
        ForegroundFill->SetWorldLocation(ModelCenter + CameraRotation.RotateVector(FillOffset));
    }
    // 씬 컬러 알파는 렌더 설정에 따라 투명도와 일치하지 않는다. 차량 깊이로 불투명 실루엣을 구한다.
    const double CenterDepth = FVector::DotProduct(ModelCenter - Projection.ViewOrigin, CameraRotation.Vector());
    ForegroundMaterial->SetScalarParameterValue(TEXT("VehicleFarDepth"), CenterDepth + ModelRadius);

    const FVector2D ClipMin = (ViewMin - Min) / DisplaySize;
    const FVector2D ClipMax = (ViewMin + ViewSize - Min) / DisplaySize;
    ForegroundMaterial->SetVectorParameterValue(TEXT("ViewClip"), FLinearColor(ClipMin.X, ClipMin.Y, ClipMax.X, ClipMax.Y));

    const FMWPodiumRibbon& Ribbon = Shot.ForegroundRibbon;
    const float Settle = Ribbon.SettleStart < 1.f ? FMath::SmoothStep(Ribbon.SettleStart, 1.f, Alpha) : 0.f;
    FLinearColor Tint = Ribbon.Tint;
    Tint.A *= FMath::Lerp(1.f, Ribbon.SettledOpacityFraction, Settle);
    if (Alpha < Shot.TrailTime.X || (!Shot.bTrailUntilDismissed && Alpha >= Shot.TrailTime.Y)) Tint.A = 0.f;
    const double RibbonScale = SizeFraction / Shot.Keys.Last().WidthFraction;
    const FVector2D RibbonAnchor = Anchor + Ribbon.SettledOffset * Settle * RibbonScale;
    const auto ToUV = [&](const FVector2D& Offset)
    {
        return (ViewMin + (RibbonAnchor + Offset * RibbonScale) * ViewSize - Min) / DisplaySize;
    };
    const FVector2D Start = ToUV(Ribbon.Start);
    const FVector2D Bend = ToUV(Ribbon.Bend);
    const FVector2D End = ToUV(Ribbon.End);
    ForegroundMaterial->SetVectorParameterValue(TEXT("RibbonStartBend"), FLinearColor(Start.X, Start.Y, Bend.X, Bend.Y));
    const double RibbonWidth = Ribbon.Width * FMath::Lerp(1.f, Ribbon.SettledWidthFraction, Settle);
    ForegroundMaterial->SetVectorParameterValue(TEXT("RibbonEndWidthAspect"),
        FLinearColor(End.X, End.Y, RibbonWidth * RibbonScale * CropScale.X, DisplaySize.Y / DisplaySize.X));
    ForegroundMaterial->SetVectorParameterValue(TEXT("RibbonTint"), Tint);
    ForegroundCapture->CaptureScene();
    Overlay.SetRenderOpacity(1.f);
    return true;
}

void AMWWinnerVehicleShowcase::UpdateTrail(const FMWWinnerVehicleShot& Shot, float Alpha)
{
    const bool bTrailInTime = Shot.bTrailUntilDismissed || Alpha < Shot.TrailTime.Y;
    if (!bTrailStarted && Shot.Trail && Alpha >= Shot.TrailTime.X && bTrailInTime
        && FMath::IsFinite(Shot.TrailScale) && Shot.TrailScale > UE_SMALL_NUMBER)
    {
        bTrailStarted = true;
        const FVector Tail(ModelBounds.Min.X, ModelBounds.GetCenter().Y, ModelBounds.GetCenter().Z);
        ActiveTrail = UNiagaraFunctionLibrary::SpawnSystemAttached(Shot.Trail, GetRootComponent(), NAME_None,
            Tail, FRotator::ZeroRotator, FVector(Shot.TrailScale), EAttachLocation::KeepRelativeOffset, true,
            ENCPoolMethod::None);
    }
    if (!bTrailInTime)
    {
        if (UNiagaraComponent* Trail = ActiveTrail.Get(); Trail && Trail->IsActive())
        {
            Trail->Deactivate();
        }
    }
}

void AMWWinnerVehicleShowcase::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (APlayerController* Controller = Viewer.Get())
    {
        Controller->HiddenActors.RemoveSingle(this);
        if (RacerHiddenByShowcase.IsValid()) Controller->HiddenActors.RemoveSingle(RacerHiddenByShowcase.Get());
    }
    if (UImage* Image = ForegroundImage.Get())
    {
        // 같은 결과 위젯을 다시 쓰더라도 이번 차량의 렌더 타깃을 브러시에 남기지 않는다.
        Image->SetRenderOpacity(0.f);
        Image->SetBrushFromMaterial(AuthoredForegroundMaterial.Get());
    }
    if (UNiagaraComponent* Trail = ActiveTrail.Get()) Trail->DestroyComponent();
    Super::EndPlay(EndPlayReason);
}

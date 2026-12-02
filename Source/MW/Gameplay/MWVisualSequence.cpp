#include "Gameplay/MWVisualSequence.h"

#include "Components/SceneComponent.h"
#include "LevelSequence.h"
#include "LevelSequenceActor.h"
#include "MovieScene.h"
#include "MovieSceneBinding.h"
#include "MovieScenePossessable.h"

bool MWVisualSequence::BindActorParts(ULevelSequence& Sequence, ALevelSequenceActor& PlayerActor, AActor& Model)
{
    UMovieScene* Scene = Sequence.GetMovieScene();
    if (!Scene || !PlayerActor.BindingOverrides) return false;
    const TInlineComponentArray<USceneComponent*> Components(&Model);
    for (const FMovieSceneBinding& Binding : AsConst(*Scene).GetBindings())
    {
        const FGuid Id = Binding.GetObjectGuid();
        UObject* Target = &Model;
        const FMovieScenePossessable* Part = Scene->FindPossessable(Id);
        if (Part && Part->GetParent().IsValid())
        {
            const FName Name(*Part->GetName());
            USceneComponent* const* Component = Components.FindByPredicate(
                [Name](const USceneComponent* Node) { return Node->GetFName() == Name; });
            if (!Component)
            {
                UE_LOG(LogTemp, Warning, TEXT("[MWVisualSequence] %s: %s에 부품 %s이 없습니다."),
                    *Sequence.GetName(), *Model.GetName(), *Name.ToString());
                return false;
            }
            Target = *Component;
        }
        PlayerActor.BindingOverrides->SetBinding(
            UE::MovieScene::FFixedObjectBindingID(Id, MovieSceneSequenceID::Root), {Target});
    }
    return true;
}

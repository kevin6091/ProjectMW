#pragma once

class AActor;
class ALevelSequenceActor;
class ULevelSequence;

namespace MWVisualSequence
{
    // 추출 시퀀스의 루트는 실물 액터, 부품 트랙은 그 액터의 동명 컴포넌트에 바인딩한다.
    bool BindActorParts(ULevelSequence& Sequence, ALevelSequenceActor& PlayerActor, AActor& Model);
}

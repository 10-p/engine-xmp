/*=============================================================================
	ALadderVolume.h.
	Copyright 1997-2002 Epic Games, Inc. All Rights Reserved.
=============================================================================*/
#if U2_RETAIL
virtual ADDMYMARKER_RESULT AddMyMarker(AActor *S);
#else
virtual INT AddMyMarker(AActor *S);
#endif
FVector FindTop(FVector V);
FVector FindCenter();
void RenderEditorInfo(FLevelSceneNode* SceneNode,FRenderInterface* RI, FDynamicActor* FDA);



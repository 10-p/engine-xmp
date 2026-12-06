#if !U2_RETAIL
void InitTemplates();
#endif

void Spawned();
void Render( FDynamicActor* Owner, FLevelSceneNode* SceneNode, TList<FDynamicLight*>* Lights, FRenderInterface* RI );
AParticleGenerator* Duplicate( ULevel* Level );
#if !U2_RETAIL
inline FColor GetBeamColor()
{
	return BeamColor.Scale( VolumeScale, bFadeAlphaOnly );
}

inline FColor GetSpriteColor()
{
	return SpriteJointColor.Scale( VolumeScale, bJointFadeAlphaOnly );
}
#endif

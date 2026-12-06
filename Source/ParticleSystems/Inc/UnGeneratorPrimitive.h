class PARTICLESYSTEMS_API UGeneratorPrimitive : public UPrimitive
{
#if U2_RETAIL
	DECLARE_CLASS(UGeneratorPrimitive,UPrimitive,0,ParticleSystems);
#else
	DECLARE_CLASS(UGeneratorPrimitive,UPrimitive,0,Engine);
#endif

	// UPrimitive interface
	virtual UBOOL PointCheck
	(
		FCheckResult	&Result,
		AActor			*Owner,
		FVector			Location,
		FVector			Extent,
		DWORD           ExtraNodeFlags
	);
	virtual UBOOL LineCheck
	(
		FCheckResult	&Result,
		AActor			*Owner,
		FVector			End,
		FVector			Start,
		FVector			Extent,
		DWORD           ExtraNodeFlags
	);
	virtual FBox GetRenderBoundingBox( const AActor* Owner );
	virtual FSphere GetRenderBoundingSphere( const AActor* Owner );
	virtual FBox GetCollisionBoundingBox( const AActor* Owner ) const;
	virtual void Destroy();
};

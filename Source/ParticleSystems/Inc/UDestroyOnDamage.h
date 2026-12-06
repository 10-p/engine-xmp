
static TArray<UDestroyOnDamage*> Instances;

UDestroyOnDamage();
void Destroy();
#if U2_RETAIL
void Notify( FVector Origin, FLOAT DamageRadius, UClass* DamageType );

static void StaticNotify( ULevel* Level, FVector Origin, FLOAT DamageRadius, UClass* DamageType );
#else
void Notify( AActor* Other, FBox& BBox );

//static void StaticNotify( ULevel* Level, FVector Origin, FLOAT DamageRadius, UClass* DamageType );
static void StaticNotify( AActor* Other );
#endif


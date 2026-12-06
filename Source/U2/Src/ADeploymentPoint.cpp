#include "U2.h"

//-----------------------------------------------------------------------------
// ADeploymentPoint.
//-----------------------------------------------------------------------------

// The point's base and wings take its tag, which is its name.
void ADeploymentPoint::PostLoad()	// (CE U2.dll 0x100024d0)
{
	guard(ADeploymentPoint::PostLoad);
	Super::PostLoad();
	Tag = FName( GetName(), FNAME_Add );
	if( Base )
		Base->Tag = Tag;
	if( Wings )
		Wings->Tag = Tag;
	unguard;
}

void ADeploymentPoint::PostBeginPlay()	// (CE U2.dll 0x10002fc0)
{
	guard(ADeploymentPoint::PostBeginPlay);
	Super::PostBeginPlay();
	if( GIsEditor )
		SetupExtraMeshes();
	unguard;
}

void ADeploymentPoint::SetupExtraMeshes()	// (CE U2.dll 0x10002c50)
{
	guard(ADeploymentPoint::SetupExtraMeshes);
    TArray<class UMaterial*> NewTeamSkins;

	// base
	Base = (ATeamMeshActor*)GetLevel()->SpawnActor( ATeamMeshActor::StaticClass(), NAME_None, Location );
	if( !Base )
	{
		debugf(TEXT("(%s)DeploymentPoint -- unable to spawn base mesh"), GetFullName() );
		return;
	}
	Base->Tag = Tag;
	Base->StaticMesh = BaseStaticMesh;
	Base->RepSkinIndex = BaseRepSkinIndex;
	for( int iSkin=0; iSkin < BaseTeamSkins.Num(); iSkin++ )
		Base->AlternateSkins.AddItem( BaseTeamSkins(iSkin) );


	// wings
	Wings = (ADeploySpinner*)GetLevel()->SpawnActor( ADeploySpinner::StaticClass(), NAME_None, Location );
	if( !Wings )
	{
		debugf(TEXT("(%s)DeploymentPoint -- unable to spawn wings mesh"), GetFullName() );
		return;
	}
	Wings->Tag = Tag;
	unguard;
}

IMPLEMENT_CLASS(ADeploymentPoint);

//-----------------------------------------------------------------------------
// AEnergySource.
//-----------------------------------------------------------------------------

// In the editor an energy source is tagged with its name.
void AEnergySource::PostBeginPlay()	// (CE U2.dll 0x10003440)
{
	guard(AEnergySource::PostBeginPlay);
	Super::PostBeginPlay();
	if( GIsEditor )
		Tag = FName( GetName(), FNAME_Add );
	unguard;
}

IMPLEMENT_CLASS(AEnergySource);

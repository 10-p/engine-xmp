/*=============================================================================
	UnCanvas.h: Unreal canvas definition.
	Copyright 2001 Epic Games, Inc. All Rights Reserved.

	Revision history:
		* Created by Andrew Scheidecker
=============================================================================*/
#if U2_RETAIL
#if !U2_STOCK_ABI
#pragma pack (push,4)	// script mirrors: laid out as the script (and Visual C++'s /Zp4) lays them out, 8-byte members on 4
#endif
#endif

/*
	UCanvas
	A high-level rendering interface used to render objects on the HUD.
*/

class ENGINE_API UCanvas : public UObject
{
	DECLARE_CLASS(UCanvas,UObject,CLASS_Transient,Engine);
	NO_DEFAULT_CONSTRUCTOR(UCanvas);
public:

	// Variables.
	UFont*			Font;
	FLOAT			SpaceX, SpaceY;
	FLOAT			OrgX, OrgY;
	FLOAT			ClipX, ClipY;
	FLOAT			CurX, CurY;
	FLOAT			Z;
	BYTE			Style;
	FLOAT			CurYL;
	FColor			Color;
	BITFIELD		bCenter:1;
	BITFIELD		bNoSmooth:1;
	INT				SizeX, SizeY;
	// (Retail's Canvas.uc, 120 bytes: no tiny font, no font names, no shared canvas utility.)
#if U2_RETAIL
	UFont			*SmallFont, *MedFont;
#else
	UFont			*TinyFont, *SmallFont, *MedFont;
#endif
	UFont			*DebugFont;	//NEW (mdf) console debugging font
#if !U2_RETAIL
	FStringNoInit	TinyFontName, SmallFontName, MedFontName;
#endif
	UViewport*		Viewport;
#if !U2_RETAIL
    FCanvasUtil*    pCanvasUtil; // shared canvas util for batching successive canvas rendering funcs
#endif

	// UCanvas interface.
	virtual void Init( UViewport* InViewport );
	virtual void Update();
	virtual void DrawTile( UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V, FLOAT UL, FLOAT VL, FLOAT Z, FPlane Color, FPlane Fog );
	virtual void DrawIcon( UMaterial* Material, FLOAT ScreenX, FLOAT ScreenY, FLOAT XSize, FLOAT YSize, FLOAT Z, FPlane Color, FPlane Fog );
	virtual void DrawPattern( UMaterial* Material, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT Scale, FLOAT OrgX, FLOAT OrgY, FLOAT Z, FPlane Color, FPlane Fog );
	virtual void VARARGS WrappedStrLenf( UFont* Font, INT& XL, INT& YL, const TCHAR* Fmt, ... );
	virtual void VARARGS WrappedPrintf( UFont* Font, UBOOL Center, const TCHAR* Fmt, ... );

	// (XMP's additions to the canvas: no slots in the retail table.)
	XMP_VIRTUAL void VARARGS WrappedStrLenf( UFont* Font, FLOAT ScaleX, FLOAT ScaleY, INT& XL, INT& YL, const TCHAR* Fmt, ... );
	XMP_VIRTUAL void VARARGS WrappedPrintf( UFont* Font, FLOAT ScaleX, FLOAT ScaleY, UBOOL Center, const TCHAR* Fmt, ... );

	XMP_VIRTUAL void WrapStringToArray( const TCHAR* Text, TArray<FString> *OutArray, float Width, UFont *Font = NULL, const TCHAR EOL='\n' );
	XMP_VIRTUAL void ClippedStrLen( UFont* Font, FLOAT ScaleX, FLOAT ScaleY, INT& XL, INT& YL, const TCHAR* Text );
	XMP_VIRTUAL void ClippedPrint( UFont* Font, FLOAT ScaleX, FLOAT ScaleY, UBOOL Center, const TCHAR* Text );

	void DrawActor( AActor* Actor, UBOOL WireFrame, UBOOL ClearZ, FLOAT DisplayFOV );

#if U2_RETAIL
	XMP_VIRTUAL void DrawTileStretched(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT AWidth, FLOAT AHeight);
	XMP_VIRTUAL void DrawTileScaled(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT NewXScale, FLOAT NewYScale);
	XMP_VIRTUAL void DrawTileBound(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	XMP_VIRTUAL void DrawTileJustified(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height, BYTE Justification);
	XMP_VIRTUAL void DrawTileScaleBound(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	XMP_VIRTUAL void VARARGS DrawTextJustified(BYTE Justification, FLOAT x1, FLOAT y1, FLOAT x2, FLOAT y2, const TCHAR* Fmt, ... );
#else
	void virtual DrawTileStretched(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT AWidth, FLOAT AHeight);
	void virtual DrawTileScaled(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT NewXScale, FLOAT NewYScale);
	void virtual DrawTileBound(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	void virtual DrawTileJustified(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height, BYTE Justification);
	void virtual DrawTileScaleBound(UMaterial* Mat, FLOAT Left, FLOAT Top, FLOAT Width, FLOAT Height);
	void virtual VARARGS DrawTextJustified(BYTE Justification, FLOAT x1, FLOAT y1, FLOAT x2, FLOAT y2, const TCHAR* Fmt, ... );
#endif


	virtual void SetClip( INT X, INT Y, INT XL, INT YL );
#if U2_RETAIL	// (The retail UCanvas's table goes on, slots 37 to 40, and has a second DrawTile, for a texture, beside the
				// material one in slot 30: read from the stock Engine.dll.)
	virtual void SetFont( UFont* Font, INT Unknown );
	virtual void DrawTileClipped( UTexture* Texture, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V );
	virtual void DrawText( FString Text, INT Unknown );
	virtual void DrawTextClipped( FString Text, INT Unknown );
	virtual void DrawTile( UTexture* Texture, FLOAT X, FLOAT Y, FLOAT XL, FLOAT YL, FLOAT U, FLOAT V );
#endif

	void TextSize( UFont* Font, const TCHAR* Text, FLOAT &XL, FLOAT &YL );
#if U2_RETAIL
	// (retail only: what the stock Engine.dll exports beside the virtuals)
	void SetPos( FLOAT X, FLOAT Y )		{ CurX = X; CurY = Y; }
	void SetOrigin( FLOAT X, FLOAT Y )	{ OrgX = X; OrgY = Y; }
	void SetClip( FLOAT X, FLOAT Y )	{ ClipX = X; ClipY = Y; }
	void GetDrawBounds( INT& X, INT& Y, INT& Width, INT& Height );		// (does nothing in the stock DLL)
	void SetDrawBounds( INT X, INT Y, INT Width, INT Height );			// (does nothing in the stock DLL)
	void DrawRectangle( INT X, INT Y, INT Width, INT Height, FColor C );
#endif

	// Natives.
	DECLARE_FUNCTION(execStrLen)
	DECLARE_FUNCTION(execDrawText)
	DECLARE_FUNCTION(execDrawTile)
	DECLARE_FUNCTION(execDrawActor)
	DECLARE_FUNCTION(execDrawTileClipped)
	DECLARE_FUNCTION(execDrawTextClipped)
	DECLARE_FUNCTION(execTextSize)
	DECLARE_FUNCTION(execDrawPortal)
	DECLARE_FUNCTION(execWrapStringToArray) // mc

	// jmw

	DECLARE_FUNCTION(execDrawTileStretched);
	DECLARE_FUNCTION(execDrawTileJustified);
	DECLARE_FUNCTION(execDrawTileScaled);
	DECLARE_FUNCTION(execDrawTextJustified);

	// mb

	DECLARE_FUNCTION(execProject);
	DECLARE_FUNCTION(execDeProject);
#if U2_RETAIL
	DECLARE_FUNCTION(execGetDrawBounds);
	DECLARE_FUNCTION(execSetDrawBounds);
	DECLARE_FUNCTION(execDrawRectangle);
#endif

    void eventReset()
    {
        ProcessEvent(FindFunctionChecked(TEXT("Reset")),NULL);
    }

private:
	// Internal functions.
#if U2_RETAIL
	void VARARGS WrappedPrint( ERenderStyle Style, INT& XL, INT& YL, UFont* Font, UBOOL Center, const TCHAR* Text );
#else
	void WrappedPrint( ERenderStyle Style, INT& XL, INT& YL, UFont* Font, FLOAT ScaleX, FLOAT ScaleY, UBOOL Center, const TCHAR* Text ); 
#endif
};

#if U2_RETAIL
#if !U2_STOCK_ABI
#pragma pack (pop)
#endif
#endif

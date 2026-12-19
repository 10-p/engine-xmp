/*=============================================================================
	UnRetailClasses.cpp: registrations of the retail Engine.u's native classes
	that XMP's Engine does not have (the retail Engine.u cannot load without
	them), and the few functions of their own the stock Engine.dll has.

	Classes declared by the retail class header (Inc/Retail/EngineClasses.h):
	ADecal, ALevelLoadingView, AProjectileSoundProxy, AWaveGenerator,
	UParticleMaterial, UShadowBitmapMaterialFallback (its two functions are
	inline in Inc/Retail/UShadowBitmapMaterialFallback.h). The noexport editor
	classes (the mesh browser's property objects) and the intrinsic ones (the
	texture and font factories, the render target) are declared in
	Inc/Retail/UnRetailClasses.h.

	Each function is written from the stock Engine.dll, its address in a comment.
=============================================================================*/

// (Windows first, for the TrueType font import's GDI calls - the stock Engine.dll imports GDI32 for them: Core
// gives HANDLE and HINSTANCE stand-ins when windows.h has not been read. As in UnMusicScript.cpp.)
#if U2_RETAIL && U2_STOCK_ABI
#pragma pack(push,8)
#include <windows.h>
#pragma pack(pop)
#endif

// (windows.h names DrawText DrawTextW, which would rename UCanvas::DrawText in this file.)
#undef DrawText
#include "EnginePrivate.h"

/*-----------------------------------------------------------------------------
	Classes with nothing of their own but the registration.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(ADecal);
IMPLEMENT_CLASS(ALevelLoadingView);
IMPLEMENT_CLASS(AProjectileSoundProxy);
IMPLEMENT_CLASS(UParticleMaterial);
IMPLEMENT_CLASS(UShadowBitmapMaterialFallback);

/*-----------------------------------------------------------------------------
	AWaveGenerator.
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(AWaveGenerator);

// (stock 0x1034de40, folded with UModel::PotentiallyVisible: "return 1", no guard. The wave generator neither
// ticks its script nor moves: whatever the script declares is driven from elsewhere.)
INT AWaveGenerator::Tick( FLOAT DeltaTime, ELevelTick TickType )
{
	return 1;
}

/*-----------------------------------------------------------------------------
	The mesh browser's property objects (noexport script classes).
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(AMeshEditProps);
IMPLEMENT_CLASS(AAnimEditProps);
IMPLEMENT_CLASS(ASequEditProps);

// (The three PostLoad are the stock's empty function 0x10439a10.)
void AMeshEditProps::PostLoad()
{
}
void AAnimEditProps::PostLoad()
{
}
void ASequEditProps::PostLoad()
{
}

// (stock 0x10439a20)
void AMeshEditProps::PostEditChange()
{
	guard(AMeshEditProps::PostEditChange);
	Super::PostEditChange();
	unguard;
}

// (stock 0x10439ad0)
void AAnimEditProps::PostEditChange()
{
	guard(AAnimEditProps::PostEditChange);
	Super::PostEditChange();
	unguard;
}

// (stock 0x10439b90)
void ASequEditProps::PostEditChange()
{
	guard(ASequEditProps::PostEditChange);
	Super::PostEditChange();
	unguard;
}

// (stock 0x10439c00: the values travel only through transient archives - copy, undo)
void AMeshEditProps::Serialize( FArchive& Ar )
{
	guard(AMeshEditProps::Serialize);
	Super::Serialize( Ar );
	if( !Ar.IsPersistent() )
	{
		Ar << NewScale << NewTranslation << NewRotation << NewMinVisBound << NewMaxVisBound << NewLODStyle;
		Ar << *(UObject**)&NewDefaultAnimation;
		for( INT i=0; i<ARRAY_COUNT(Material); i++ )
			Ar << *(UObject**)&Material[i];
		for( INT i=0; i<ARRAY_COUNT(MaterialOrder); i++ )
			Ar << MaterialOrder[i];
		for( INT i=0; i<ARRAY_COUNT(OrigMat); i++ )
			Ar << OrigMat[i];
	}
	unguard;
}

// (stock 0x10439f30)
void AAnimEditProps::Serialize( FArchive& Ar )
{
	guard(AAnimEditProps::Serialize);
	Super::Serialize( Ar );
	if( !Ar.IsPersistent() )
		Ar << GlobalCompression;
	unguard;
}

// (stock 0x10439fd0)
void ASequEditProps::Serialize( FArchive& Ar )
{
	guard(ASequEditProps::Serialize);
	Super::Serialize( Ar );
	if( !Ar.IsPersistent() )
		Ar << NewRate << NewCompression << NewSeqName;
	unguard;
}

/*-----------------------------------------------------------------------------
	Texture and font import (intrinsic classes; only the editor uses them).
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(UTextureFactory);
IMPLEMENT_CLASS(UFontFactory);
IMPLEMENT_CLASS(UTrueTypeFontFactory);

// (stock 0x1035be70)
void UTextureFactory::StaticConstructor()
{
	guard(UTextureFactory::StaticConstructor);
	SupportedClass = UTexture::StaticClass();
	new(Formats)FString(TEXT("bmp;Bitmap files;pcx;PC Painbrush files"));
	bCreateNew = 0;
	unguard;
}

// (stock 0x1035be30)
UTextureFactory::UTextureFactory()
{
	guard(UTextureFactory::UTextureFactory);
	unguard;
}

// The image file headers the texture import reads (UT's FBitmapFileHeader, FBitmapInfoHeader, FPCXFileHeader,
// FTGAFileHeader; the DDS header is the magic and a DDSURFACEDESC2, of which only these fields are read).
#pragma pack(push,1)
struct FBitmapFileHeader
{
	_WORD	bfType;				// 0x0 'BM'
	DWORD	bfSize;				// 0x2
	_WORD	bfReserved1;		// 0x6
	_WORD	bfReserved2;		// 0x8
	DWORD	bfOffBits;			// 0xa
};
struct FBitmapInfoHeader
{
	DWORD	biSize;				// 0xe
	INT		biWidth;			// 0x12
	INT		biHeight;			// 0x16
	_WORD	biPlanes;			// 0x1a
	_WORD	biBitCount;			// 0x1c
	DWORD	biCompression;		// 0x1e
	DWORD	biSizeImage;		// 0x22
	DWORD	biXPelsPerMeter;	// 0x26
	DWORD	biYPelsPerMeter;	// 0x2a
	INT		biClrUsed;			// 0x2e
	DWORD	biClrImportant;		// 0x32
};
struct FPCXFileHeader
{
	BYTE	Manufacturer;		// Always 10.
	BYTE	Version;			// PCX file version.
	BYTE	Encoding;			// 1=run-length, 0=none.
	BYTE	BitsPerPixel;		// 1,2,4, or 8.
	_WORD	XMin;				// Dimensions of the image.
	_WORD	YMin;
	_WORD	XMax;
	_WORD	YMax;
	_WORD	XDotsPerInch;		// Horizontal printer resolution.
	_WORD	YDotsPerInch;		// Vertical printer resolution.
	BYTE	OldColorMap[48];	// Old colormap info data.
	BYTE	Reserved1;			// Must be 0.
	BYTE	NumPlanes;			// Number of color planes (1, 3, 4, etc).
	_WORD	BytesPerLine;		// Number of bytes per scanline.
	_WORD	PaletteType;		// How to interpret palette: 1=color, 2=gray.
	_WORD	HScreenSize;		// Horizontal monitor size.
	_WORD	VScreenSize;		// Vertical monitor size.
	BYTE	Reserved2[54];		// Must be 0.
};
struct FTGAFileHeader
{
	BYTE	IdFieldLength;
	BYTE	ColorMapType;
	BYTE	ImageTypeCode;		// 2 for uncompressed RGB format
	_WORD	ColorMapOrigin;
	_WORD	ColorMapLength;
	BYTE	ColorMapEntrySize;
	_WORD	XOrigin;
	_WORD	YOrigin;
	_WORD	Width;
	_WORD	Height;
	BYTE	BitsPerPixel;
	BYTE	ImageDescriptor;
};
struct FDDSFileHeader
{
	DWORD	Magic;				// 0x0 'DDS '
	DWORD	dwSize;				// 0x4 (the DDSURFACEDESC2 from here)
	DWORD	dwFlags;			// 0x8
	DWORD	dwHeight;			// 0xc
	DWORD	dwWidth;			// 0x10
	DWORD	dwLinearSize;		// 0x14
	DWORD	dwDepth;			// 0x18
	DWORD	dwMipMapCount;		// 0x1c
	DWORD	dwAlphaBitDepth;	// 0x20
	DWORD	dwReserved;			// 0x24
	DWORD	lpSurface;			// 0x28
	DWORD	ColorKeys[8];		// 0x2c (four DDCOLORKEY)
	DWORD	ddpfSize;			// 0x4c (the DDPIXELFORMAT)
	DWORD	ddpfFlags;			// 0x50
	DWORD	ddpfFourCC;			// 0x54
	DWORD	ddpfRest[5];		// 0x58
	DWORD	ddsCaps[4];			// 0x6c
	DWORD	dwTextureStage;		// 0x7c
};
#pragma pack(pop)

// (stock 0x1035bf40, its guard "UTextureFactory::FactoryCreate") UT99/UT2003's texture import before the file
// types were told apart by the extension: the first format whose header fits is taken. BMP (8 bit with a
// palette, 24 bit, 16 bit as G16; no RLE), PCX (8 bit with its palette, 24 bit in three planes - UT99's decoder,
// which writes a run's count byte and steps one pixel per byte), TGA (uncompressed only: 32, 24, 16 bit) and DDS
// (DXT1/3/5 with its mipmaps); then a name ending in _A<nn> is linked into its animation.
UObject* UTextureFactory::FactoryCreateBinary( UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context, const TCHAR* Type, const BYTE*& Buffer, const BYTE* BufferEnd, FFeedbackContext* Warn )
{
	guard(UTextureFactory::FactoryCreate);
	UTexture* Texture = NULL;

	const FTGAFileHeader*    TGA   = (FTGAFileHeader *)Buffer;
	const FPCXFileHeader*    PCX   = (FPCXFileHeader *)Buffer;
	const FBitmapFileHeader* bmf   = (FBitmapFileHeader *)(Buffer + 0);
	const FBitmapInfoHeader* bmhdr = (FBitmapInfoHeader *)(Buffer + sizeof(FBitmapFileHeader));
	const FDDSFileHeader*	 DDS   = (FDDSFileHeader *)Buffer;

	// Validate it.
	INT Length = BufferEnd - Buffer;

	//
	// BMP
	//
	if( (Length>=sizeof(FBitmapFileHeader)+sizeof(FBitmapInfoHeader)) && Buffer[0]=='B' && Buffer[1]=='M' )
	{
		if( (bmhdr->biWidth&(bmhdr->biWidth-1)) || (bmhdr->biHeight&(bmhdr->biHeight-1)) )
		{
			Warn->Logf( NAME_Warning, TEXT("Texture dimensions are not powers of two") );
			return NULL;
		}
		if( bmhdr->biCompression != 0 )	// (BI_RGB)
		{
			Warn->Logf( NAME_Warning, TEXT("RLE compression of BMP images not supported") );
			return NULL;
		}
		if( bmhdr->biPlanes==1 && bmhdr->biBitCount==8 )
		{
			// Do palette.
			UPalette* Palette = new( InParent, NAME_None, RF_Public )UPalette;
			const BYTE* bmpal = (BYTE*)Buffer + sizeof(FBitmapFileHeader) + sizeof(FBitmapInfoHeader);
			Palette->Colors.Empty();

			UBOOL UseAlpha = 0;
			for( INT i=0; i<Min<INT>(NUM_PAL_COLORS,bmhdr->biClrUsed?bmhdr->biClrUsed:NUM_PAL_COLORS); i++ )
				if( bmpal[i*4+3] != 0 )
				{
					UseAlpha = 1;
					break;
				}

			// (UT's: polygon flags put in the object flags)
			if( UseAlpha )
				Flags = (Flags | PF_AlphaTexture) & ~PF_Masked;

			// Set texture properties.
			Texture = CastChecked<UTexture>(StaticConstructObject( Class, InParent, Name, Flags ) );
			Texture->Init( bmhdr->biWidth, bmhdr->biHeight );
			Texture->PostLoad();

			for( INT i=0; i<Min<INT>(NUM_PAL_COLORS,bmhdr->biClrUsed?bmhdr->biClrUsed:NUM_PAL_COLORS); i++ )
				new( Palette->Colors )FColor( bmpal[i*4+2], bmpal[i*4+1], bmpal[i*4+0], UseAlpha ? bmpal[i*4+3] : 255 );
			while( Palette->Colors.Num()<NUM_PAL_COLORS )
				new(Palette->Colors)FColor(0,0,0,255);
			Texture->Palette = Palette->ReplaceWithExisting();

			// Copy upside-down scanlines.
			for( INT y=0; y<bmhdr->biHeight; y++ )
				appMemcpy
				(
					&Texture->Mips(0).DataArray((bmhdr->biHeight - 1 - y) * bmhdr->biWidth),
					(BYTE*)Buffer + bmf->bfOffBits + y * Align(bmhdr->biWidth,4),
					bmhdr->biWidth
				);
		}
		else if( bmhdr->biPlanes==1 && bmhdr->biBitCount==24 )
		{
			// Set texture properties.
			Texture = CastChecked<UTexture>(StaticConstructObject( Class, InParent, Name, Flags ) );
			Texture->Format = TEXF_RGBA8;
			Texture->Init( bmhdr->biWidth, bmhdr->biHeight );
			Texture->PostLoad();

			// Copy upside-down scanlines (rows unpadded, as UT's: the stock's too, 0x1035bf40, compared rev2).
			const BYTE* Ptr = (BYTE*)Buffer + bmf->bfOffBits;
			for( INT y=0; y<bmhdr->biHeight; y++ )
			{
				BYTE* DestPtr = &Texture->Mips(0).DataArray((bmhdr->biHeight - 1 - y) * bmhdr->biWidth * 4);
				BYTE* SrcPtr = (BYTE*) &Ptr[y * bmhdr->biWidth * 3];
				for( INT x=0; x<bmhdr->biWidth; x++ )
				{
					*DestPtr++ = *SrcPtr++;
					*DestPtr++ = *SrcPtr++;
					*DestPtr++ = *SrcPtr++;
					*DestPtr++ = 0xFF;
				}
			}
		}
		else if( bmhdr->biPlanes==1 && bmhdr->biBitCount==16 )
		{
			Texture = CastChecked<UTexture>(StaticConstructObject( Class, InParent, Name, Flags ) );
			Texture->Format = TEXF_G16;
			Texture->Init( bmhdr->biWidth, bmhdr->biHeight );
			Texture->PostLoad();

			// Copy upside-down scanlines.
			const BYTE* Ptr = (BYTE*)Buffer + bmf->bfOffBits;
			for( INT y=0; y<bmhdr->biHeight; y++ )
			{
				_WORD* DestPtr = (_WORD*)&Texture->Mips(0).DataArray((bmhdr->biHeight - 1 - y) * bmhdr->biWidth * 2);
				_WORD* SrcPtr = (_WORD*) &Ptr[y * bmhdr->biWidth * 2];
				appMemcpy( DestPtr, SrcPtr, bmhdr->biWidth * 2 );
			}
		}
		else
		{
			Warn->Logf( NAME_Warning, TEXT("BMP uses an unsupported format (%i/%i)"), bmhdr->biPlanes, bmhdr->biBitCount );
			return NULL;
		}
	}
	//
	// PCX
	//
	else if( Length >= sizeof(FPCXFileHeader) && PCX->Manufacturer==10 )
	{
		INT NewU = PCX->XMax + 1 - PCX->XMin;
		INT NewV = PCX->YMax + 1 - PCX->YMin;
		if( (NewU&(NewU-1)) || (NewV&(NewV-1)) )
		{
			Warn->Logf( NAME_Warning, TEXT("Texture dimensions are not powers of two") );
			return NULL;
		}
		else if( PCX->NumPlanes==1 && PCX->BitsPerPixel==8 )
		{
			// Set texture properties.
			Texture = CastChecked<UTexture>(StaticConstructObject( Class, InParent, Name, Flags ) );
			Texture->Init( NewU, NewV );
			Texture->PostLoad();

			// Import it.
			BYTE* DestPtr	= &Texture->Mips(0).DataArray(0);
			BYTE* DestEnd	= DestPtr + Texture->Mips(0).DataArray.Num();
			Buffer += 128;
			while( DestPtr < DestEnd )
			{
				BYTE Color = *Buffer++;
				if( (Color & 0xc0) == 0xc0 )
				{
					INT RunLength = Color & 0x3f;
					Color     = *Buffer++;
					appMemset( DestPtr, Color, Min(RunLength,(INT)(DestEnd - DestPtr)) );
					DestPtr  += RunLength;
				}
				else *DestPtr++ = Color;
			}

			// Do the palette.
			UPalette* Palette = new( InParent, NAME_None, RF_Public )UPalette;
			BYTE* PCXPalette = (BYTE *)(BufferEnd - NUM_PAL_COLORS * 3);
			Palette->Colors.Empty();
			for( INT i=0; i<NUM_PAL_COLORS; i++ )
				new(Palette->Colors)FColor(PCXPalette[i*3+0],PCXPalette[i*3+1],PCXPalette[i*3+2],255);
			Texture->Palette = Palette->ReplaceWithExisting();
		}
		else if( PCX->NumPlanes==3 && PCX->BitsPerPixel==8 )
		{
			// Set texture properties.
			Texture = CastChecked<UTexture>(StaticConstructObject( Class, InParent, Name, Flags ) );
			Texture->Format = TEXF_RGBA8;
			Texture->Init( NewU, NewV );
			Texture->PostLoad();

			// Copy upside-down scanlines.
			Buffer += 128;
			INT CountU = Min<INT>(PCX->BytesPerLine,NewU);
			TArray<BYTE>& Dest = Texture->Mips(0).DataArray;
			for( INT i=0; i<NewV; i++ )
			{
				// We need to decode image one line per time building RGB image color plane by color plane.
				for( INT ColorPlane=2; ColorPlane>=0; ColorPlane-- )
				{
					for( INT j=0; j<CountU; j++ )
					{
						INT RunLength = 1;
						if( (*Buffer & 0xc0)==0xc0 )
							RunLength = Min( *Buffer & 0x3f, CountU - j );
						BYTE Color = *Buffer++;
						for( INT k=j; k<j+RunLength; k++ )
							Dest( (i*NewU+k)*4 + ColorPlane ) = Color;
					}
				}
			}
		}
		else
		{
			Warn->Logf( NAME_Warning, TEXT("PCX uses an unsupported format (%i/%i)"), PCX->NumPlanes, PCX->BitsPerPixel );
			return NULL;
		}
	}
	//
	// TGA
	//
	else if( Length >= sizeof(FTGAFileHeader) && TGA->ImageTypeCode == 2 ) // 2 = Uncompressed
	{
		if( TGA->BitsPerPixel == 32 )
		{
			Texture = CastChecked<UTexture>(StaticConstructObject(Class,InParent,Name,Flags));
			Texture->Format = TEXF_RGBA8;
			Texture->Init(TGA->Width,TGA->Height);
			Texture->PostLoad();

			BYTE*	IdData = (BYTE*)TGA + sizeof(FTGAFileHeader);
			BYTE*	ColorMap = IdData + TGA->IdFieldLength;
			DWORD*	ImageData = (DWORD*) (ColorMap + (TGA->ColorMapEntrySize + 4) / 8 * TGA->ColorMapLength);
			DWORD*	TextureData = (DWORD*) &Texture->Mips(0).DataArray(0);

			for( INT Y=0; Y<TGA->Height; Y++ )
				appMemcpy(TextureData + Y * TGA->Width,ImageData + (TGA->Height - Y - 1) * TGA->Width,TGA->Width * 4);
		}
		else if( TGA->BitsPerPixel == 16 )
		{
			Texture = CastChecked<UTexture>(StaticConstructObject(Class,InParent,Name,Flags));
			Texture->Format = TEXF_G16;
			Texture->Init(TGA->Width,TGA->Height);
			Texture->PostLoad();

			BYTE*	IdData = (BYTE*)TGA + sizeof(FTGAFileHeader);
			BYTE*	ColorMap = IdData + TGA->IdFieldLength;
			_WORD*	ImageData = (_WORD*) (ColorMap + (TGA->ColorMapEntrySize + 4) / 8 * TGA->ColorMapLength);
			_WORD*	TextureData = (_WORD*) &Texture->Mips(0).DataArray(0);

			// Monochrome 16-bit format - terrain heightmaps.
			for( INT Y=0; Y<TGA->Height; Y++ )
				appMemcpy(TextureData + Y * TGA->Width,ImageData + (TGA->Height - Y - 1) * TGA->Width,TGA->Width * 2);
		}
		else if( TGA->BitsPerPixel == 24 )
		{
			Texture = CastChecked<UTexture>(StaticConstructObject(Class,InParent,Name,Flags));
			Texture->Format = TEXF_RGBA8;
			Texture->Init(TGA->Width,TGA->Height);
			Texture->PostLoad();

			BYTE*	IdData = (BYTE*)TGA + sizeof(FTGAFileHeader);
			BYTE*	ColorMap = IdData + TGA->IdFieldLength;
			BYTE*	ImageData = (BYTE*) (ColorMap + (TGA->ColorMapEntrySize + 4) / 8 * TGA->ColorMapLength);
			DWORD*	TextureData = (DWORD*) &Texture->Mips(0).DataArray(0);

			// (Each pixel read as a dword, the fourth byte made opaque: the stock's.)
			for( INT Y=0; Y<TGA->Height; Y++ )
			{
				DWORD* DestPtr = TextureData + Y * TGA->Width;
				BYTE* SrcPtr = ImageData + (TGA->Height - Y - 1) * TGA->Width * 3;
				for( INT X=0; X<TGA->Width; X++, SrcPtr+=3 )
					*DestPtr++ = *(DWORD*)SrcPtr | 0xff000000;
			}
		}
		else
		{
			Warn->Logf( NAME_Warning, TEXT("TGA uses an unsupported bit-depth: %u"), TGA->BitsPerPixel );
			return NULL;
		}
	}
	//
	// DDS
	//
	else if( Length >= sizeof(FDDSFileHeader) && DDS->Magic==0x20534444 )
	{
		if( !(DDS->dwFlags & 0x80000) )	// (DDSD_LINEARSIZE)
		{
			Warn->Logf( NAME_Warning, TEXT("DDSD_LINEARSIZE flag is not set") );
			return NULL;
		}
		DWORD FourCC = DDS->ddpfFourCC;
		if( (FourCC&0xFF) == 'D' && ((FourCC>>8)&0xFF) == 'X' && ((FourCC>>16)&0xFF) == 'T' )
		{
			Texture = CastChecked<UTexture>(StaticConstructObject(Class,InParent,Name,Flags));
			Texture->Format = TEXF_NODATA;

			switch( (FourCC>>24)&0xFF )
			{
			case '1':
				Texture->Format = TEXF_DXT1;
				break;
			case '3':
				Texture->Format = TEXF_DXT3;
				break;
			case '5':
				Texture->Format = TEXF_DXT5;
				break;
			default:
				Warn->Logf( NAME_Warning, TEXT("DXT%c is not currently supported."), (FourCC>>24)&0xFF );
				return NULL;
			}

			Texture->Init(DDS->dwWidth,DDS->dwHeight);
			Texture->PostLoad();
			Texture->Mips.Empty();

			INT w = DDS->dwWidth;
			INT h = DDS->dwHeight;
			INT NumMipmaps = DDS->dwMipMapCount>0 ? DDS->dwMipMapCount : 1;
			Buffer += sizeof(FDDSFileHeader);
			Length -= sizeof(FDDSFileHeader);
			for( INT m=0; m<NumMipmaps; m++ )
			{
				INT wtmp = Max<INT>( w, 4 );
				INT htmp = Max<INT>( h, 4 );
				INT MipmapSize = Texture->Format==TEXF_DXT1 ? wtmp*htmp/2 : wtmp*htmp;
				FMipmap* NewMipmap = new(Texture->Mips)FMipmap( Max(Texture->UBits-m,0), Max(Texture->VBits-m,0), MipmapSize );
				check( MipmapSize <= Length );
				appMemcpy( &NewMipmap->DataArray(0), Buffer, MipmapSize );
				Buffer += MipmapSize;
				Length -= MipmapSize;
				w = (w+1)/2;
				h = (h+1)/2;
			}
		}
		else
		{
			Warn->Logf( NAME_Warning, TEXT("Format %04x is not DXTn"), FourCC );
			return NULL;
		}
	}
	else
	{
		// Unknown format.
		Warn->Logf( NAME_Warning, TEXT("Bad image format for texture import") );
		return NULL;
	}

	// See if part of an animation sequence.
	check(Texture);
	if( appStrlen(Texture->GetName())>=4 )
	{
		TCHAR Temp[256];
		appStrcpy( Temp, Texture->GetName() );
		TCHAR* End = Temp + appStrlen(Temp) - 4;
		if( End[0]=='_' && appToUpper(End[1])=='A' && appIsDigit(End[2]) && appIsDigit(End[3]) )
		{
			INT i = appAtoi( End+2 );
			debugf( NAME_Log, TEXT("Texture animation frame %i: %s"), i, Texture->GetName() );
			if( i>0 )
			{
				appSprintf( End+2, TEXT("%02i"), i-1 );
				UTexture* Other = FindObject<UTexture>( Texture->GetOuter(), Temp );
				if( Other )
				{
					Other->AnimNext = Texture;
					debugf( NAME_Log, TEXT("   Linked to previous: %s"), Other->GetName() );
				}
			}
			if( i<99 )
			{
				appSprintf( End+2, TEXT("%02i"), i+1 );
				UTexture* Other = FindObject<UTexture>( Texture->GetOuter(), Temp );
				if( Other )
				{
					Texture->AnimNext = Other;
					debugf( NAME_Log, TEXT("   Linked to next: %s"), Other->GetName() );
				}
			}
		}
	}

	return Texture;
	unguard;
}

// (stock 0x1035a2a0, no guard)
void UFontFactory::StaticConstructor()
{
	SupportedClass = UFont::StaticClass();
}

// (stock 0x1035a2b0)
UFontFactory::UFontFactory()
{
	guard(UFontFactory::UFontFactory);
	unguard;
}

// A glyph box border pixel of a font bitmap, always read in the first mipmap: 255 in a palettized one, the
// colour B,G,R = 0xdb,0x00,0x6b in an RGBA one (inline in the stock helpers below).
static inline UBOOL IsFontBorder( UTexture* Texture, INT X, INT Y )
{
	BYTE* Data = &Texture->Mips(0).DataArray(0);
	if( Texture->Format == TEXF_RGBA8 )
	{
		BYTE* Pixel = Data + (X + Y * Texture->USize) * 4;
		return Pixel[0] == 0xdb && Pixel[1] == 0x00 && Pixel[2] == 0x6b;
	}
	return Data[X + Y * Texture->USize] == 255;
}

// (stock 0x1035a0a0, Y in a register, no guard) UT2003's ScanFontBox: the glyph box whose upper left corner is
// X,Y; its size in XL,YL.
static UBOOL ScanFontBox( UTexture* Texture, INT X, INT Y, INT& XL, INT& YL )
{
	INT NewXL = 1;
	while( IsFontBorder(Texture,X+NewXL,Y) && !IsFontBorder(Texture,X+NewXL,Y+1) )
		NewXL++;
	if( !IsFontBorder(Texture,X+NewXL,Y) )
		return 0;
	INT NewYL = 1;
	while( IsFontBorder(Texture,X,Y+NewYL) && !IsFontBorder(Texture,X+1,Y+NewYL) )
		NewYL++;
	if( !IsFontBorder(Texture,X,Y+NewYL) )
		return 0;
	XL = NewXL - 1;
	YL = NewYL - 1;
	return 1;
}

// (stock 0x10359f30, the texture in a register, no guard) The borders are cleared: in an RGBA bitmap the whole
// pixel of each mipmap where the first mipmap has the border colour, in a palettized one every 255.
static void ClearFontBorders( UTexture* Texture )
{
	if( Texture->Format == TEXF_RGBA8 )
	{
		for( INT i=0; i<Texture->Mips.Num(); i++ )
		{
			BYTE* Data = &Texture->Mips(i).DataArray(0);
			for( INT Y=0; Y<Texture->VSize; Y++ )
				for( INT X=0; X<Texture->USize; X++ )
					if( IsFontBorder(Texture,X,Y) )
					{
						BYTE* Pixel = Data + (X + Y * Texture->USize) * 4;
						Pixel[0] = 0;
						Pixel[1] = 0;
						Pixel[2] = 0;
						Pixel[3] = 0;
					}
		}
	}
	else
	{
		for( INT i=0; i<Texture->Mips.Num(); i++ )
			for( INT j=0; j<Texture->Mips(i).DataArray.Num(); j++ )
				if( Texture->Mips(i).DataArray(j) == 255 )
					Texture->Mips(i).DataArray(j) = 0;
	}
}

// (stock 0x105c8618) Codepage 850 -> Latin-1 (UT2003's FontRemap).
static BYTE FontRemap[256] =
{
	  0,  1,  2,  3,  4,  5,  6,  7,  8,  9, 10, 11, 12, 13, 14, 15,
	 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31,
	 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
	 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62, 63,
	 64, 65, 66, 67, 68, 69, 70, 71, 72, 73, 74, 75, 76, 77, 78, 79,
	 80, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
	 96, 97, 98, 99,100,101,102,103,104,105,106,107,108,109,110,111,
	112,113,114,115,116,117,118,119,120,121,122,123,124,125,126,127,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,  0,
	 26,173,184,156,207,190,124,245, 28,184,166,174,170,196,169,238,
	248,241,253,252,239,230,244,250,247,251,248,175,172,171,243,168,
	183,181,182,199,142,143,146,128,212,144,210,211,222,214,215,216,
	209,165,227,224,226,229,153,158,157,235,233,234,154,237,231,225,
	133,160,131,196,132,134,145,135,138,130,136,137,141,161,140,139,
	208,164,149,162,147,228,148,246,155,151,163,150,129,236,232,152,
};

// (stock 0x1035aef0: UT2003's font import for the retail font - characters and textures in the font - with
// RGBA bitmaps too; in the stock it lives in TTFontImport.cpp)
UObject* UFontFactory::FactoryCreateBinary( UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context, const TCHAR* Type, const BYTE*& Buffer, const BYTE* BufferEnd, FFeedbackContext* Warn )
{
	guard(UFontFactory::FactoryCreateBinary);
	check(Class==UFont::StaticClass());
	UFont* Font = new( InParent, Name, Flags )UFont;
	UTexture* Texture = CastChecked<UTexture>( UTextureFactory::FactoryCreateBinary( UTexture::StaticClass(), Font, NAME_None, 0, Context, Type, Buffer, BufferEnd, Warn ) );
	Font->Textures.AddItem( Texture );
	if( !Texture )
		return NULL;
	if( Texture->Format == TEXF_RGBA8 )
		Texture->bAlphaTexture = 1;
	else
		Texture->bMasked = 1;
	Font->Characters.AddZeroed( 256 );

	// Scan in all glyphs, starting at 32.
	INT i = 32;
	INT Y = 0;
	do
	{
		INT X = 0;
		while( !IsFontBorder(Texture,X,Y) && Y<Texture->VSize )
		{
			X++;
			if( X >= Texture->USize )
			{
				X = 0;
				if( ++Y >= Texture->VSize )
					break;
			}
		}

		// All glyphs in this row.
		if( Y < Texture->VSize )
		{
			INT XL=0, YL=0, MaxYL=0;
			while( i<Font->Characters.Num() && ScanFontBox(Texture,X,Y,XL,YL) )
			{
				Font->Characters(i).StartU = X+1;
				Font->Characters(i).StartV = Y+1;
				Font->Characters(i).USize  = XL;
				Font->Characters(i).VSize  = YL;
				X += XL + 1;
				i++;
				if( YL > MaxYL )
					MaxYL = YL;
			}
			Y += MaxYL + 1;
		}
	} while( i<Font->Characters.Num() && Y<Texture->VSize );

	ClearFontBorders( Texture );

	// Remap old fonts.
	TArray<FFontCharacter> Old = Font->Characters;
	for( i=0; i<Font->Characters.Num(); i++ )
		Font->Characters(i) = Old(FontRemap[i]);
	return Font;
	unguard;
}

// (stock 0x1035a2f0: XMP's Editor/Src/TTFontImport.cpp without Kerning and the drop shadows)
void UTrueTypeFontFactory::StaticConstructor()
{
	guard(UTrueTypeFontFactory::StaticConstructor);

	SupportedClass		= UFont::StaticClass();
	bCreateNew			= 1;
	bShowPropertySheet	= 1;
	bShowCategories		= 0;
	AutoPriority        = -1;
	Description			= TEXT("Font Imported From TrueType");
	InContextCommand	= TEXT("Import TrueType Font");
	OutOfContextCommand	= TEXT("Import TrueType Font");
	FontName			= TEXT("MS Sans Serif");
	Height				= 16.0;
	USize				= 256;
	VSize				= 256;
	XPad				= 1;
	YPad				= 1;
	Gamma				= 0.7f;
	Count				= 256;
	AntiAlias			= 0;
	Chars				= TEXT("");
	Wildcard			= TEXT("");
	Path				= TEXT("");
	Style				= 400;	// (FW_NORMAL)
	Italic				= 0;
	Underline			= 0;
	new(GetClass(),TEXT("Style"),             RF_Public)UIntProperty  (CPP_PROPERTY(Style            ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Italic"),            RF_Public)UBoolProperty (CPP_PROPERTY(Italic           ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Underline"),         RF_Public)UBoolProperty (CPP_PROPERTY(Underline        ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("FontName"),          RF_Public)UStrProperty  (CPP_PROPERTY(FontName         ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Height"),            RF_Public)UFloatProperty(CPP_PROPERTY(Height           ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("USize"),             RF_Public)UIntProperty  (CPP_PROPERTY(USize            ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("VSize"),             RF_Public)UIntProperty  (CPP_PROPERTY(VSize            ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("XPad"),              RF_Public)UIntProperty  (CPP_PROPERTY(XPad             ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("YPad"),              RF_Public)UIntProperty  (CPP_PROPERTY(YPad             ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Count"),             RF_Public)UIntProperty  (CPP_PROPERTY(Count            ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Gamma"),             RF_Public)UFloatProperty(CPP_PROPERTY(Gamma            ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Chars"),             RF_Public)UStrProperty  (CPP_PROPERTY(Chars            ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("AntiAlias"),         RF_Public)UBoolProperty (CPP_PROPERTY(AntiAlias        ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("UnicodeRange"),      RF_Public)UStrProperty  (CPP_PROPERTY(UnicodeRange     ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Path"),              RF_Public)UStrProperty  (CPP_PROPERTY(Path             ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("Wildcard"),          RF_Public)UStrProperty  (CPP_PROPERTY(Wildcard         ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("ExtendBoxTop"),      RF_Public)UIntProperty  (CPP_PROPERTY(ExtendBoxTop     ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("ExtendBoxBottom"),   RF_Public)UIntProperty  (CPP_PROPERTY(ExtendBoxBottom  ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("ExtendBoxRight"),    RF_Public)UIntProperty  (CPP_PROPERTY(ExtendBoxRight   ), TEXT(""), CPF_Edit );
	new(GetClass(),TEXT("ExtendBoxLeft"),     RF_Public)UIntProperty  (CPP_PROPERTY(ExtendBoxLeft    ), TEXT(""), CPF_Edit );

	unguard;
}

// (stock 0x1035aa80: only the string members' constructors)
UTrueTypeFontFactory::UTrueTypeFontFactory()
{
}
#if U2_STOCK_ABI	// (the import draws the font with GDI: natively FactoryCreateNew is at the end of the file)
// (stock 0x10359ed0, no guard) A hexadecimal digit's value, for UnicodeRange.
static INT FromHex( TCHAR Ch )
{
	if( Ch>='0' && Ch<='9' )
		return Ch-'0';
	else if( Ch>='a' && Ch<='f' )
		return 10+Ch-'a';
	else if( Ch>='A' && Ch<='F' )
		return 10+Ch-'A';
	appErrorf(TEXT("Expecting digit, got character %i"),Ch);
	return 0;
}

// (stock 0x1035b240) Renders a Windows TrueType font with GDI into texture pages: XMP's TTFontImport.cpp without
// the kerning, the drop shadows and the case remapping of the characters. Characters past the first 256 come
// from the files Path/Wildcard name and from UnicodeRange ("hex-hex,..."), remapped to follow on from 256.
UObject* UTrueTypeFontFactory::FactoryCreateNew( UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context, FFeedbackContext* Warn )
{
	guard(UTrueTypeFontFactory::FactoryCreateNew);
	check(Class==UFont::StaticClass());

	// Create font and its texture.
	UFont* Font = new( InParent, Name, Flags )UFont;

	Font->IsRemapped = 0;
	Font->XPad = XPad-1;
	Font->YPad = YPad-1;
	TMap<TCHAR,TCHAR> InverseMap;

	UBOOL UseFiles = Wildcard!=TEXT("") && Path!=TEXT("");
	UBOOL UseRange = UnicodeRange != TEXT("");

	if( UseFiles || UseRange )
	{
		Font->IsRemapped = 1;
		// Map (ASCII)
		for( TCHAR c=0;c<256;c++ )
		{
			Font->CharRemap.Set( c, c );
			InverseMap.Set( c, c );
		}

		// (Chars in XMP's source, which hides the member of that name here.)
		TArray<BYTE> Used;
		Used.AddZeroed(65536);

		if( UseFiles )
		{
			// find all characters in specified path/wildcard
			TArray<FString> Files = GFileManager->FindFiles( *(Path*Wildcard),1,0 );
			for( TArray<FString>::TIterator it(Files); it; ++it )
			{
				FString S;
				verify(appLoadFileToString(S,*(Path * *it)));
				for( INT i=0; i<S.Len(); i++ )
					Used((*S)[i]) = 1;
			}
			GWarn->Logf(TEXT("Checked %d files"), Files.Num() );
		}

		if( UseRange )
		{
			Warn->Logf(TEXT("UnicodeRange <%s>:"),*UnicodeRange);
			INT From = 0;
			INT To = 0;
			UBOOL HadDash = 0;
			for( const TCHAR* C=*UnicodeRange; *C; C++ )
			{
				if( (*C>='A' && *C<='F') || (*C>='a' && *C<='f') || (*C>='0' && *C<='9') )
				{
					if( HadDash )
						To = 16*To + FromHex(*C);
					else
						From = 16*From + FromHex(*C);
				}
				else
				if( *C=='-' )
					HadDash = 1;
				else
				if( *C==',' )
				{
					GWarn->Logf(TEXT("Adding unicode character range %x-%x (%d-%d)"),From,To,From,To);
					for( INT i=From;i<=To&&i>=0&&i<65536;i++ )
						Used(i) = 1;
					HadDash=0;
					From=0;
					To=0;
				}
			}
			GWarn->Logf(TEXT("Adding unicode character range %x-%x (%d-%d)"),From,To,From,To);
			for( INT i=From;i<=To&&i>=0&&i<65536;i++ )
				Used(i) = 1;
		}

		INT j=256;
		INT Min=65536, Max=0;
		for( INT i=256; i<65536; i++ )
			if( Used(i) )
			{
				if( i < Min )
					Min = i;
				if( i > Max )
					Max = i;
				Font->CharRemap.Set( i, j );
				InverseMap.Set( j++, i );
			}

		// Add space for characters.
		Font->Characters.AddZeroed(j);
		GWarn->Logf(TEXT("Importing %d characters (unicode range %04x-%04x)"), j, Min, Max);
	}
	else
		Font->Characters.AddZeroed(256);

	// Create the Windows font. (The stock multiplies by 1/72 as a double.)
	HDC tempDC = CreateCompatibleDC( NULL );
	INT nHeight = -appRound((FLOAT)GetDeviceCaps(tempDC, LOGPIXELSY) * Height * (1.0/72.0));
	DeleteDC( tempDC );

	HFONT F = TCHAR_CALL_OS(
		CreateFontW(nHeight, 0, 0, 0, Style, Italic, Underline, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, AntiAlias ? ANTIALIASED_QUALITY : NONANTIALIASED_QUALITY, VARIABLE_PITCH, *FontName),
		CreateFontA(nHeight, 0, 0, 0, Style, Italic, Underline, 0, ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, AntiAlias ? ANTIALIASED_QUALITY : NONANTIALIASED_QUALITY, VARIABLE_PITCH, TCHAR_TO_ANSI(*FontName)) );
	if( !F )
	{
		Warn->Logf( NAME_Error, TEXT("CreateFont failed: %s"), appGetSystemErrorMessage() );
		return NULL;
	}

	// Create DC
	HDC dc = CreateCompatibleDC( NULL );
	if( !dc )
	{
		Warn->Logf( NAME_Error, TEXT("CreateDC failed: %s"), appGetSystemErrorMessage() );
		return NULL;
	}

	// Create bitmap
	HBITMAP B;
	if( AntiAlias )
	{
		BITMAPINFO* pBI = (BITMAPINFO*)appMalloc(sizeof(BITMAPINFO), TEXT("FontImport"));

		pBI->bmiHeader.biSize          = sizeof(BITMAPINFOHEADER);
		pBI->bmiHeader.biWidth         = USize;
		pBI->bmiHeader.biHeight        = VSize;
		pBI->bmiHeader.biPlanes        = 1;      //  Must be 1
		pBI->bmiHeader.biBitCount      = 24;
		pBI->bmiHeader.biCompression   = BI_RGB;
		pBI->bmiHeader.biSizeImage     = 0;
		pBI->bmiHeader.biXPelsPerMeter = 0;
		pBI->bmiHeader.biYPelsPerMeter = 0;
		pBI->bmiHeader.biClrUsed       = 0;
		pBI->bmiHeader.biClrImportant  = 0;

		void* pvBmp;
		B = CreateDIBSection((HDC)NULL,
								pBI,
								DIB_RGB_COLORS,
								&pvBmp,
								NULL,
								0);
		appFree( pBI );
	}
	else
		B = CreateBitmap( USize, VSize, 1, 1, NULL);

	if( !B )
	{
		Warn->Logf( NAME_Error, TEXT("CreateBitmap failed: %s"), appGetSystemErrorMessage() );
		return NULL;
	}

	SelectObject( dc, F );
	SelectObject( dc, B );
	SetTextColor( dc, 0x00ffffff );
	SetBkColor( dc, 0x00000000 );

	// clear the bitmap
	HBRUSH Black = CreateSolidBrush(0x00000000);
	RECT   r     = {0, 0, USize, VSize};
	FillRect( dc, &r, Black );

	INT X=0, Y=0, RowHeight=0;
	INT CurrentTexture=0;
	for( INT Ch=0; Ch<Font->Characters.Num(); Ch++ )
	{
		// Skip if this ASCII character if it isn't in the list of characters to import.
		if( Ch<256 && Chars!=TEXT("") && (!Ch || !appStrchr(*Chars, Ch)) )
			continue;

		// Get text size.
		SIZE Size;
		TCHAR Tmp[5];
		if( Font->IsRemapped )
		{
			TCHAR *p = InverseMap.Find(Ch);
			Tmp[0] = p ? *p : 32;
		}
		else
			Tmp[0] = Ch;
		Tmp[1] = 0;
		GetTextExtentPoint32W( dc, Tmp, 1, &Size );

		// If it doesn't fit right here, advance to next line.
		if( Size.cx + X + 2 > USize)
		{
			Y         = Y + RowHeight + YPad;
			RowHeight = 0;
			X         = 0;
		}
		INT OldRowHeight = RowHeight;
		if( Size.cy > RowHeight )
			RowHeight = Size.cy;

		// new page
		if( Y+RowHeight>VSize )
		{
			Font->Textures.AddItem( CreateTextureFromDC( Font, (DWORD)dc, Y+OldRowHeight, CurrentTexture ) );
			CurrentTexture++;

			// blank out DC
			HBRUSH Black = CreateSolidBrush(0x00000000);
			RECT   r     = {0, 0, USize, VSize};
			FillRect( dc, &r, Black );

			X = 0;
			Y = 0;
			RowHeight = 0;
		}

		// Set font character information.
		Font->Characters(Ch).StartU = Clamp<INT>(X-ExtendBoxLeft, 0, USize-1);
		Font->Characters(Ch).StartV = Clamp<INT>(Y+1-ExtendBoxTop, 0, VSize-1);
		Font->Characters(Ch).USize  = Clamp<INT>(Size.cx+ExtendBoxLeft+ExtendBoxRight, 0, USize-Font->Characters(Ch).StartU);
		Font->Characters(Ch).VSize  = Clamp<INT>(Size.cy+ExtendBoxTop+ExtendBoxBottom, 0, VSize-Font->Characters(Ch).StartV);
		Font->Characters(Ch).TextureIndex = CurrentTexture;

		// Draw character into font and advance.
		TextOutW( dc, X, Y, Tmp, 1 );
		X = X + Size.cx + XPad;
	}
	// save final page
	Font->Textures.AddItem( CreateTextureFromDC( Font, (DWORD)dc, Y+RowHeight, CurrentTexture ) );
	GWarn->Logf(TEXT("Font used %d textures"), CurrentTexture+1);

	DeleteDC( dc );
	DeleteObject( B );

	// Success.
	return Font;

	unguard;
}

// (stock 0x1035ab20) A font page from the DC's bitmap: RGBA, the red value in all four bytes (any lit pixel
// full white unless antialiased), then compressed to DXT5.
UTexture* UTrueTypeFontFactory::CreateTextureFromDC( UFont* Font, DWORD Indc, INT RowHeight, INT TextureNum )
{
	guard(UTrueTypeFontFactory::CreateTextureFromDC);

	HDC dc = (HDC)Indc;

	// Create texture for page.
	UTexture* Texture = new(Font)UTexture;
	Texture->Format = TEXF_RGBA8;
	Texture->Init( USize, 1<<appCeilLogTwo(RowHeight) );
	Texture->LODSet = LODSET_None;

	if( AntiAlias )
		Texture->bAlphaTexture = 1;
	else
		Texture->bMasked = 1;

	Texture->PostLoad();

	FString TextureString = FString::Printf( TEXT("%s_Page"), Font->GetName() );
	if( TextureNum < 26 )
		TextureString = TextureString + FString::Printf(TEXT("%c"), 'A'+TextureNum);
	else
		TextureString = TextureString + FString::Printf(TEXT("%c%c"), 'A'+TextureNum/26, 'A'+TextureNum%26 );

	if( !StaticFindObject( NULL, Texture->GetOuter(), *TextureString ) )
		Texture->Rename( *TextureString );
	else
		GWarn->Logf( TEXT("A texture named %s already exists!"), *TextureString );

	// Copy bitmap data to texture page.
	for( INT i=0; i<Texture->USize; i++ )
	{
		for( INT j=0; j<Texture->VSize; j++ )
		{
			BYTE Value = GetRValue( GetPixel( dc, i, j ) );
			if( !AntiAlias && Value )
				Value = 0xFF;
			Texture->Mips(0).DataArray(4 * (i + j * Texture->USize) + 0) = Value;
			Texture->Mips(0).DataArray(4 * (i + j * Texture->USize) + 1) = Value;
			Texture->Mips(0).DataArray(4 * (i + j * Texture->USize) + 2) = Value;
			Texture->Mips(0).DataArray(4 * (i + j * Texture->USize) + 3) = Value;
		}
	}

	Texture->Compress( TEXF_DXT5, 1, NULL );

	return Texture;
	unguard;
}
#endif
/*-----------------------------------------------------------------------------
	URenderTarget and FStaticRenderTarget (build 829's FStaticTexture under
	another name; nothing in the stock DLLs creates one).
-----------------------------------------------------------------------------*/

IMPLEMENT_CLASS(URenderTarget);

// (stock 0x10469ce0)
URenderTarget::URenderTarget()
{
	guard(URenderTarget::URenderTarget);
	RenderTargetInterface = new FStaticRenderTarget(this);
	unguard;
}

// (stock 0x10467130)
void URenderTarget::Destroy()
{
	guard(URenderTarget::Destroy);
	delete RenderTargetInterface;
	RenderTargetInterface = NULL;
	Super::Destroy();
	unguard;
}

// (stock 0x104650c0)
FBaseTexture* URenderTarget::GetRenderInterface()
{
	return RenderTargetInterface;
}

// (stock 0x10467a80)
FStaticRenderTarget::FStaticRenderTarget(URenderTarget* InTexture)
{
	Texture = InTexture;
	CacheId = MakeCacheID(CID_RenderTexture,Texture);
	LastRevision = 1;
}

// (stock 0x103feac0, folded with FStaticCubemap's)
QWORD FStaticRenderTarget::GetCacheId()
{
	return CacheId;
}

// (stock 0x10465030)
INT FStaticRenderTarget::GetRevision()
{
	if(Texture->bRealtimeChanged)
	{
		LastRevision++;
		Texture->bRealtimeChanged = 0;
	}
	return LastRevision;
}

// (stock 0x10465050)
INT FStaticRenderTarget::GetWidth()
{
	return Texture->USize;
}

// (stock 0x10465060)
INT FStaticRenderTarget::GetHeight()
{
	return Texture->VSize;
}

// (stock 0x104669e0: as FStaticTexture::GetFirstMip 0x10466290)
INT FStaticRenderTarget::GetFirstMip()
{
	return Min<BYTE>( Texture->Mips.Num()-1, (&UTexture::__Client->NoneDetail)[Texture->LODSet] );
}

// (stock 0x10465070)
INT FStaticRenderTarget::GetNumMips()
{
	return Texture->Mips.Num();
}

// (stock 0x10465080)
ETextureFormat FStaticRenderTarget::GetFormat()
{
	return (ETextureFormat) Texture->Format;
}

// (stock 0x10465090)
ETexClampMode FStaticRenderTarget::GetUClamp()
{
	return (ETexClampMode) Texture->UClampMode;
}

// (stock 0x104650a0)
ETexClampMode FStaticRenderTarget::GetVClamp()
{
	return (ETexClampMode) Texture->VClampMode;
}

// (stock 0x10466a20)
void* FStaticRenderTarget::GetRawTextureData(INT MipIndex)
{
	guard(FStaticRenderTarget::GetRawTextureData);
	if(!Texture->bParametric)
		Texture->Mips(MipIndex).DataArray.Load();
	return &Texture->Mips(MipIndex).DataArray(0);
	unguard;
}

// (stock 0x10466ac0: build 829's FStaticTexture::GetTextureData - the retail FStaticTexture's (UnTex.cpp, stock
// 0x10466370) without its check for missing data, and DXT rows always copied one by one. No retail package
// holds a render target and no stock DLL makes one: the game never calls this.)
void FStaticRenderTarget::GetTextureData(INT MipIndex,void* Dest,INT DestStride,ETextureFormat DestFormat,UBOOL ColoredMips)
{
	guard(FStaticRenderTarget::GetTextureData);

	FMipmap&		Mipmap = Texture->Mips(MipIndex);
	ETextureFormat	SourceFormat = (ETextureFormat) Texture->Format;

	if(!Texture->bParametric)
		Mipmap.DataArray.Load();

	if( ColoredMips )
	{
		// The colour runs from blue for the first mipmap to red for the last; the 16 bit colour of the DXT
		// blocks is the 555 one, in the block's upper half.
		INT		NumMips = Texture->Mips.Num();
		INT		Middle = Abs( MipIndex - (NumMips / 2) / NumMips );
		FLOAT	Fraction = MipIndex * 255.f / NumMips;
		FColor	MipColor;
		MipColor.B = (BYTE)(INT)( 255.f - Fraction );
		MipColor.G = (BYTE)(INT)( Middle * 255.f );
		MipColor.R = (BYTE)(INT)( Fraction );
		MipColor.A = 128;

		if( DestFormat == TEXF_DXT1 )
		{
			QWORD	ColorPattern = (QWORD)MipColor.HiColor555() << 32;
			INT		USize		= Max(Mipmap.USize,4),
					VSize		= Max(Mipmap.VSize,4),
					NumRows		= VSize / 4,
					NumColums	= USize / 4;
			BYTE*	Dummy		= (BYTE*) Dest;
			for( INT Y=0; Y<NumRows; Y++ )
			{
				QWORD* DestData = (QWORD*) Dummy;
				for( INT X=0; X<NumColums; X++ )
					*(DestData++) = ColorPattern;
				Dummy += DestStride;
			}
		}
		else if( (DestFormat == TEXF_DXT3) || (DestFormat == TEXF_DXT5) )
		{
			// Alpha is set to 0.5.
			QWORD	ColorPattern = (QWORD)MipColor.HiColor555() << 32,
#if __GNUG__
					AlphaPattern = (DestFormat == TEXF_DXT3) ? 0x7777777777777777LLU : 0x8081ffffffffffffLLU;
#else
					AlphaPattern = (DestFormat == TEXF_DXT3) ? 0x7777777777777777 : 0x8081ffffffffffff;
#endif
			INT		USize		= Max(Mipmap.USize,4),
					VSize		= Max(Mipmap.VSize,4),
					NumRows		= VSize / 4,
					NumColums	= USize / 4;
			BYTE*	Dummy		= (BYTE*) Dest;
			for( INT Y=0; Y<NumRows; Y++ )
			{
				QWORD* DestData = (QWORD*) Dummy;
				for( INT X=0; X<NumColums; X++ )
				{
					*(DestData++) = AlphaPattern;
					*(DestData++) = ColorPattern;
				}
				Dummy += DestStride;
			}
		}
		else if( DestFormat == TEXF_RGBA8 )
		{
			DWORD	Color = MipColor.DWColor();
			DWORD*	DestData = (DWORD*) Dest;
			for( INT i=DestStride * Mipmap.VSize / 4; i>0; --i )
				*(DestData++) = Color;
		}
	}
	else if( DestFormat == TEXF_DXT1 || DestFormat == TEXF_DXT3 || DestFormat == TEXF_DXT5 )
	{
		check(SourceFormat == DestFormat);

		BYTE*	SourceData = &Mipmap.DataArray(0);
		BYTE*	DestData = (BYTE*) Dest;
		INT		USize = Max(Mipmap.USize,4),
				VSize = Max(Mipmap.VSize,4),
				NumRows = VSize / 4,
				SourceStride = GetBytesPerPixel(SourceFormat,USize) * 4;

		for( INT Y=0; Y<NumRows; Y++ )
		{
			appMemcpy(DestData,SourceData,SourceStride);
			SourceData += SourceStride;
			DestData += DestStride;
		}
	}
	else if( SourceFormat == DestFormat )
	{
		// No format conversion.
		BYTE*	SourceData = &Mipmap.DataArray(0);
		BYTE*	DestData = (BYTE*) Dest;
		INT		SourceStride = GetBytesPerPixel(SourceFormat,Mipmap.USize);

		if( SourceStride == DestStride )
			appMemcpy(DestData,SourceData,SourceStride * Mipmap.VSize);
		else
		{
			for( INT Y=0; Y<Mipmap.VSize; Y++ )
			{
				appMemcpy(DestData,SourceData,SourceStride);
				SourceData += SourceStride;
				DestData += DestStride;
			}
		}
	}
	else if( SourceFormat == TEXF_P8 && DestFormat == TEXF_RGBA8 )
	{
		// Expand palettized texture to 32-bit RGBA (stock palette 0x107689d0).
		static DWORD	Palette[256];
		BYTE*			SourceData = &Mipmap.DataArray(0);

		appMemcpy(Palette,&Texture->Palette->Colors(0),Texture->Palette->Colors.Num() * sizeof(FColor));
		if(Texture->bMasked)
			Palette[0] = 0;

		DWORD*	DestData = (DWORD*) Dest;
		INT		Width = Mipmap.USize,
				DestSkip = DestStride / sizeof(DWORD),
				Height = Mipmap.VSize;

		for( INT Y=0; Y<Height; Y++ )
		{
			for( INT X=0; X<Width; X++ )
				DestData[X] = Palette[SourceData[X]];
			DestData += DestSkip;
			SourceData += Width;
		}
	}
	else if( SourceFormat == TEXF_G16 && DestFormat == TEXF_RGBA8 )
	{
		// Expand 16-bit greyscale to 32-bit RGBA.
		_WORD*	SourceData = (_WORD*) &Mipmap.DataArray(0);
		FColor*	DestData = (FColor*) Dest;

		for( INT Y=0; Y<Mipmap.VSize; Y++ )
		{
			for( INT X=0; X<Mipmap.USize; X++ )
			{
				BYTE	Intensity = (*SourceData++) >> 8;
				*DestData++ = FColor(Intensity,Intensity,Intensity,255);
			}
			DestData += (DestStride - Mipmap.USize * sizeof(FColor)) / sizeof(FColor);
		}
	}

	if(!GIsEditor && !Texture->bParametric)
		Mipmap.DataArray.Unload();

	unguardf((TEXT("%s"),Texture->GetPathName()));
}

#if !U2_STOCK_ABI
// Natively the factory (an editor's importer; the game makes no fonts) has no GDI drawing of a TrueType font: it says
// so and makes nothing. (The stock-ABI build's, from stock 0x1035b240, is above.)
UObject* UTrueTypeFontFactory::FactoryCreateNew( UClass* Class, UObject* InParent, FName Name, DWORD Flags, UObject* Context, FFeedbackContext* Warn )
{
	guard(UTrueTypeFontFactory::FactoryCreateNew);
	Warn->Logf( NAME_Error, TEXT("TrueType font import needs Windows (GDI): %s not made"), *Name );
	return NULL;
	unguard;
}
#endif

/*-----------------------------------------------------------------------------
	The End.
-----------------------------------------------------------------------------*/

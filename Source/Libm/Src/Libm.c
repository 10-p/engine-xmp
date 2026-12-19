/*=============================================================================
	Libm.c: the C library's double-precision functions the game computes with, as
	CORE-MATH's correctly rounded ones (the native and web builds).

	The stock game computes them on the x87 (fsin, fcos, fpatan, fyl2x and the C
	runtime's x87 acos, asin and pow), whose results are the correctly rounded
	double ones in all but rare cases; every C library rounds some of them
	otherwise, and each its own way (glibc, bionic, musl). These definitions take
	the place of the C library's for the whole program (Core's appSin and the
	others, Golem, the recovered Karma), hidden so that they bind inside it.
=============================================================================*/

double cr_sin( double );
double cr_cos( double );
void cr_sincos( double, double*, double* );
double cr_tan( double );
double cr_asin( double );
double cr_acos( double );
double cr_atan( double );
double cr_atan2( double, double );
double cr_exp( double );
double cr_log( double );
double cr_pow( double, double );

#ifdef _WIN32
// A Windows program exports nothing it is not asked to: the definitions bind inside it as they are.
#define LIBM_API
#else
#define LIBM_API __attribute__((visibility("hidden")))
#endif

LIBM_API double sin( double X )							{ return cr_sin( X ); }
LIBM_API double cos( double X )							{ return cr_cos( X ); }
LIBM_API void sincos( double X, double* S, double* C )	{ cr_sincos( X, S, C ); }
LIBM_API double tan( double X )							{ return cr_tan( X ); }
LIBM_API double asin( double X )						{ return cr_asin( X ); }
LIBM_API double acos( double X )						{ return cr_acos( X ); }
LIBM_API double atan( double X )						{ return cr_atan( X ); }
LIBM_API double atan2( double Y, double X )				{ return cr_atan2( Y, X ); }
LIBM_API double exp( double X )							{ return cr_exp( X ); }
LIBM_API double log( double X )							{ return cr_log( X ); }
LIBM_API double pow( double X, double Y )				{ return cr_pow( X, Y ); }

#ifdef _WIN32
// The float sincosf the compiler makes of a sinf and a cosf of one value, as the C runtime's sinf and cosf: MinGW-w64's
// C runtime has its own in the object that defines sincos too, which would clash with the one above. (Libm.c is
// compiled with -fno-builtin there, so these two calls are not made into a sincosf again.)
float sinf( float );
float cosf( float );
LIBM_API void sincosf( float X, float* S, float* C )
{
	*S = sinf( X );
	*C = cosf( X );
}

// C23's roundeven, which CORE-MATH's functions call (__builtin_roundeven without SSE4.1) and MinGW-w64's C runtime
// lacks: to the nearest integer, a tie to the even one, in any rounding mode.
double round( double );
LIBM_API double roundeven( double X )
{
	double R = round( X );
	if( R - X == 0.5 || X - R == 0.5 )
		R = 2.0 * round( X * 0.5 );
	return R;
}
#endif

//=============================================================================
// UIFeastNodes.h
//=============================================================================

#if U2_RETAIL
static UComponent* GetComponent( FString Name, UComponent* Helper )
{
	Name=Name.Caps();
	if( Name==TEXT("PARENT")	) return Helper->GetParent();
	if( Name==TEXT("ROOT")		) return Helper->GetRoot();
	if( Name==TEXT("STATE")		) return DynamicCastChecked<UMultiStateComponent>(Helper)->GetState();
//	if( Name==TEXT("CONSOLE")	) return Helper->GetConsole();
//	if( Name==TEXT("PLAYER")	) return Helper->GetPlayerOwner();

	return Helper->FindLooseComponent(uiName(Name));
};



#pragma warning (push)
#pragma warning (disable : 4706) // assignment within conditional expression
#pragma warning (disable : 4800) // forcing value to bool 'true' or 'false' (performance warning)

// A node's id is the argument of its specialization, which Visual C++ lets the body name as T, the primary
// template's parameter. To clang and GCC T is unknown there: it is the number of the line two above, where
// "template<> struct FeastNode<UNIQUE_ID>" stands (UNIQUE_ID is __LINE__).
#if __clang__ || !defined(_MSC_VER)
#define T (__LINE__-2)
#endif

template<> struct FeastNode<UNIQUE_ID>
{
	DEF_ID			(T);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("Field");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' IDENTIFIER:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		FString objName, propName;

		if( Operands[0].AsString(objName) )
		{
			C=GetComponent( objName, (UComponent*)UserData );
			if(!C){ debugf(NAME_Warning, TEXT("EvaluateField: Invalid component name '%s'"), *objName);	return false; }
		}
		else
		{
			if( !Operands[0].AsComponent(C)	){ debugf(NAME_Warning, TEXT("EvaluateField: Invalid component"));	return false; }
		}
		if( !Operands[1].AsString(propName)	){ debugf(NAME_Warning, TEXT("EvaluateField: Invalid property name"));	return false; }

		NOTE(debugf(TEXT("EvaluateField: Object: '%s'  Property: '%s'"), *C->GetName(), *propName ));

		propName=propName.Caps();
		if( propName==TEXT("WIDTH")				){ Result = C->GetWidth();										return true; }
		if( propName==TEXT("HEIGHT")			){ Result = C->GetHeight();										return true; }
		if( propName==TEXT("X")					){ Result = C->GetX();											return true; }
		if( propName==TEXT("Y")					){ Result = C->GetY();											return true; }
		if( propName==TEXT("ScreenX")			){ Result = C->GetScreenCoords().X;								return true; }
		if( propName==TEXT("ScreenY")			){ Result = C->GetScreenCoords().Y;								return true; }
		if( propName==TEXT("ALPHA")				){ Result = C->GetAlpha();										return true; }
		if( propName==TEXT("R")					){ Result = C->GetR();											return true; }
		if( propName==TEXT("G")					){ Result = C->GetG();											return true; }
		if( propName==TEXT("B")					){ Result = C->GetB();											return true; }
		if( propName==TEXT("A")					){ Result = C->GetAlpha();										return true; }
		if( propName==TEXT("SliderValue")		){ Result = DynamicCastChecked<USlider>(C)->GetValue();			return true; }
		if( propName==TEXT("SliderNormValue")	){ Result = DynamicCastChecked<USlider>(C)->Value;				return true; }
		if( propName==TEXT("SliderIntValue")	){ Result = DynamicCastChecked<USlider>(C)->GetIntValue();		return true; }
		if( propName==TEXT("SliderStringValue")	){ Result = DynamicCastChecked<USlider>(C)->GetStringValue();	return true; }
		if( C=GetComponent(propName,C)			){ Result = C;													return true; }	// yes assignment not compare.

		debugf(NAME_Warning, TEXT("EvaluateField: Property not found '%s'"),*(propName));
	EVALUATE_NT_END
};

#pragma warning (pop)

#if __clang__ || !defined(_MSC_VER)
#undef T
#endif
#else
// The expression grammar of Exp() accessors (CE UI.dll: ParseExpression 0x1004b5e0 registers it,
// EvaluateExpression 0x10052110 evaluates it): FEAST's standard nodes, less StandardFeastNodes.h's identifier, and
// the UI's. A node's number is CE's: the lexer and the parser get the nodes in that order.
//   Width, Height, X, Y, ScreenX, ScreenY, Alpha, R, G, B, A, Parent, Root, State	the owner's (the component the
//		accessor belongs to); after a component ("Parent.Width") that component's. The slider values (SliderValue,
//		SliderNormValue, SliderIntValue, SliderStringValue) only after one.
//   Parent<Name>	the owner's nearest container named Name (loosely: Name, Name0, Name1...).
//   Comp.Name		the component in Comp named loosely Name.
// The names are case sensitive, and a property name is never a component's name (".X" is the X coordinate).

#include <math.h>

#define EPSILON 0.001f

#define UI_TOKEN_NODE(N,Priority,Name,Regex) \
	template<> struct FeastNode<N> \
	{ \
		DEF_ID			(N); \
		DEF_TYPE		(NT_Token); \
		DEF_PRIORITY	(Priority); \
		DEF_NAME		(Name); \
		DEF_REGEX		(Regex); \
	};

#define UI_STRUCTURE_NODE(N,R,P) \
	template<> struct FeastNode<N> \
	{ \
		DEF_ID			(0); \
		DEF_TYPE		(NT_NonTerminal); \
		DEF_NAME		("StructureNode") \
		DEF_RULE		(R); \
		DEF_PRODUCTION	(P); \
		EVALUATE_NT_START(0) \
			debugf(NAME_Warning, TEXT("Attempting to evaluate StructureNode: '%s'/'%s'"), GetRule(), GetProduction()); \
		EVALUATE_NT_END \
	};

/*----------------------------------------------------------------------------
	Tokens.
----------------------------------------------------------------------------*/

UI_TOKEN_NODE(	13,	0,	"Dot",			"."				)
UI_TOKEN_NODE(	21,	1,	"Whitespace",	"[ \\t\\n]*"	)
UI_TOKEN_NODE(	29,	1,	"EolComment",	"//.*"			)
UI_TOKEN_NODE(	37,	1,	"BlockComment",	"\\/\\*"		)

/*----------------------------------------------------------------------------
	Terminals and non-terminals, in CE's order.
----------------------------------------------------------------------------*/

// (CE UI.dll 0x1002a7d0)
template<> struct FeastNode<45>
{
	DEF_ID			(45);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermWidth");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("WIDTH");
	DEF_REGEX		("Width");

	EVALUATE_T_START
		Result = ((UComponent*)UserData)->GetSize().Width;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002a8f0)
template<> struct FeastNode<46>
{
	DEF_ID			(46);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprWidth");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' WIDTH:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprWidth: Invalid component")); return false; }
		Result = C->GetSize().Width;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x1002aaa0)
template<> struct FeastNode<48>
{
	DEF_ID			(48);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermHeight");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("HEIGHT");
	DEF_REGEX		("Height");

	EVALUATE_T_START
		Result = ((UComponent*)UserData)->GetSize().Height;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002abc0)
template<> struct FeastNode<49>
{
	DEF_ID			(49);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprHeight");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' HEIGHT:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprHeight: Invalid component")); return false; }
		Result = C->GetSize().Height;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10014b70)
template<> struct FeastNode<50>
{
	DEF_ID			(50);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermDecInteger");
	DEF_RULE		("integer");
	DEF_PRODUCTION	("DECINTEGER");
	DEF_REGEX		("[0-9]+");

	EVALUATE_T_START
		Term = Term.Left( inNode->NodeGetToken()->mLexemeLen );
		Result = appAtoi( *Term );
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002ad70)
template<> struct FeastNode<51>
{
	DEF_ID			(51);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermX");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("X");
	DEF_REGEX		("X");

	EVALUATE_T_START
		Result = ((UComponent*)UserData)->GetLocation().X;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002ae90)
template<> struct FeastNode<52>
{
	DEF_ID			(52);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprX");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' X:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprX: Invalid component")); return false; }
		Result = C->GetLocation().X;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x1002b040)
template<> struct FeastNode<54>
{
	DEF_ID			(54);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermY");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("Y");
	DEF_REGEX		("Y");

	EVALUATE_T_START
		Result = ((UComponent*)UserData)->GetLocation().Y;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002b160)
template<> struct FeastNode<55>
{
	DEF_ID			(55);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprY");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' Y:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprY: Invalid component")); return false; }
		Result = C->GetLocation().Y;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10018270)
template<> struct FeastNode<57>
{
	DEF_ID			(57);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermScreenX");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("SCREENX");
	DEF_REGEX		("ScreenX");

	EVALUATE_T_START
		Result = ((UComponent*)UserData)->GetScreenCoords().X;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x100183f0)
template<> struct FeastNode<58>
{
	DEF_ID			(58);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprScreenX");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' SCREENX:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprScreenX: Invalid component")); return false; }
		Result = C->GetScreenCoords().X;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10018640)
template<> struct FeastNode<60>
{
	DEF_ID			(60);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermScreenY");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("SCREENY");
	DEF_REGEX		("ScreenY");

	EVALUATE_T_START
		Result = ((UComponent*)UserData)->GetScreenCoords().Y;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x100187c0)
template<> struct FeastNode<61>
{
	DEF_ID			(61);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprScreenY");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' SCREENY:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprScreenY: Invalid component")); return false; }
		Result = C->GetScreenCoords().Y;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10018a10)
template<> struct FeastNode<63>
{
	DEF_ID			(63);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermAlpha");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("ALPHA");
	DEF_REGEX		("Alpha");

	EVALUATE_T_START
		Result = (INT)((UComponent*)UserData)->GetAlpha();
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10018b80)
template<> struct FeastNode<64>
{
	DEF_ID			(64);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprAlpha");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' ALPHA:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprAlpha: Invalid component")); return false; }
		Result = (INT)C->GetAlpha();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10014d70)
template<> struct FeastNode<66>
{
	DEF_ID			(66);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermHexInteger");
	DEF_RULE		("integer");
	DEF_PRODUCTION	("HEXINTEGER");
	DEF_REGEX		("0[xX][0-9a-fA-F]+");

	EVALUATE_T_START
		Term = Term.Left( inNode->NodeGetToken()->mLexemeLen );
		Result = appAtoi( *Term );
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002b310)
template<> struct FeastNode<69>
{
	DEF_ID			(69);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermR");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("COLORR");
	DEF_REGEX		("R");

	EVALUATE_T_START
		Result = (INT)((UComponent*)UserData)->GetColor().R;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002b430)
template<> struct FeastNode<70>
{
	DEF_ID			(70);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprR");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' COLORR:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprR: Invalid component")); return false; }
		Result = (INT)C->GetColor().R;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x1002b5e0)
template<> struct FeastNode<72>
{
	DEF_ID			(72);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermG");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("COLORG");
	DEF_REGEX		("G");

	EVALUATE_T_START
		Result = (INT)((UComponent*)UserData)->GetColor().G;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002b700)
template<> struct FeastNode<73>
{
	DEF_ID			(73);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprG");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' COLORG:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprG: Invalid component")); return false; }
		Result = (INT)C->GetColor().G;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x1002b8b0)
template<> struct FeastNode<75>
{
	DEF_ID			(75);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermB");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("COLORB");
	DEF_REGEX		("B");

	EVALUATE_T_START
		Result = (INT)((UComponent*)UserData)->GetColor().B;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1002b9d0)
template<> struct FeastNode<76>
{
	DEF_ID			(76);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprB");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' COLORB:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprB: Invalid component")); return false; }
		Result = (INT)C->GetColor().B;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x100190b0)
template<> struct FeastNode<78>
{
	DEF_ID			(78);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermA");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("COLORA");
	DEF_REGEX		("A");

	EVALUATE_T_START
		Result = (INT)((UComponent*)UserData)->GetAlpha();
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10019220)
template<> struct FeastNode<79>
{
	DEF_ID			(79);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprA");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' COLORA:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprA: Invalid component")); return false; }
		Result = (INT)C->GetAlpha();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10014f70)
template<> struct FeastNode<82>
{
	DEF_ID			(82);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermBinInteger");
	DEF_RULE		("integer");
	DEF_PRODUCTION	("BININTEGER");
	DEF_REGEX		("0[bB][0-1]+");

	EVALUATE_T_START
		Term = Term.Left( inNode->NodeGetToken()->mLexemeLen );
		Result = appAtoi( *Term );
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10019450)
template<> struct FeastNode<84>
{
	DEF_ID			(84);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermSliderValue");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("SLIDERVALUE");
	DEF_REGEX		("SliderValue");

	EVALUATE_T_START
		Result = 0;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10030a10)
template<> struct FeastNode<85>
{
	DEF_ID			(85);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprSliderValue");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' SLIDERVALUE:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprSliderValue: Invalid component")); return false; }
		Result = DynamicCastChecked<USlider>(C)->GetValue();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10019640)
template<> struct FeastNode<87>
{
	DEF_ID			(87);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermSliderNormValue");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("SLIDERNORMVALUE");
	DEF_REGEX		("SliderNormValue");

	EVALUATE_T_START
		Result = 0;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10030bd0)
template<> struct FeastNode<88>
{
	DEF_ID			(88);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprSliderNormValue");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' SLIDERNORMVALUE:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprSliderNormValue: Invalid component")); return false; }
		Result = DynamicCastChecked<USlider>(C)->Value;
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10019830)
template<> struct FeastNode<90>
{
	DEF_ID			(90);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermSliderIntValue");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("SLIDERINTVALUE");
	DEF_REGEX		("SliderIntValue");

	EVALUATE_T_START
		Result = 0;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10030d80)
template<> struct FeastNode<91>
{
	DEF_ID			(91);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprSliderIntValue");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' SLIDERINTVALUE:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprSliderIntValue: Invalid component")); return false; }
		Result = DynamicCastChecked<USlider>(C)->GetIntValue();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10019a20)
template<> struct FeastNode<93>
{
	DEF_ID			(93);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermSliderStringValue");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("SLIDERSTRINGVALUE");
	DEF_REGEX		("SliderStringValue");

	EVALUATE_T_START
		Result = 0;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10035da0)
template<> struct FeastNode<94>
{
	DEF_ID			(94);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprSliderStringValue");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' SLIDERSTRINGVALUE:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprSliderStringValue: Invalid component")); return false; }
		Result = DynamicCastChecked<USlider>(C)->GetStringValue();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10019c50)
template<> struct FeastNode<96>
{
	DEF_ID			(96);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermParent");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("PARENT");
	DEF_REGEX		("Parent");

	EVALUATE_T_START
		Result = (UComponent*)((UComponent*)UserData)->GetParent();
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10019dc0)
template<> struct FeastNode<97>
{
	DEF_ID			(97);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprParent");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' PARENT:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprParent: Invalid component")); return false; }
		Result = (UComponent*)C->GetParent();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10015170)
template<> struct FeastNode<98>
{
	DEF_ID			(98);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermOctInteger");
	DEF_RULE		("integer");
	DEF_PRODUCTION	("OCTINTEGER");
	DEF_REGEX		("0[qQ][0-7]+");

	EVALUATE_T_START
		Term = Term.Left( inNode->NodeGetToken()->mLexemeLen );
		Result = appAtoi( *Term );
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10019ff0)
template<> struct FeastNode<99>
{
	DEF_ID			(99);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermRoot");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("ROOT");
	DEF_REGEX		("Root");

	EVALUATE_T_START
		Result = ((UComponent*)UserData)->GetRoot();
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x1001a160)
template<> struct FeastNode<100>
{
	DEF_ID			(100);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprRoot");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' ROOT:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprRoot: Invalid component")); return false; }
		Result = C->GetRoot();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10030f30)
template<> struct FeastNode<102>
{
	DEF_ID			(102);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermState");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("STATE");
	DEF_REGEX		("State");

	EVALUATE_T_START
		Result = DynamicCastChecked<UMultiStateComponent>((UComponent*)UserData)->GetState();
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10031060)
template<> struct FeastNode<103>
{
	DEF_ID			(103);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprState");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' STATE:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprState: Invalid component")); return false; }
		Result = DynamicCastChecked<UMultiStateComponent>(C)->GetState();
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10035f60) Below the property names' priority, so that they are never identifiers.
template<> struct FeastNode<105>
{
	DEF_ID			(105);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(0);
	DEF_NAME		("TermIdentifier");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("IDENTIFIER");
	DEF_REGEX		("[a-zA-Z_]([a-zA-Z0-9_])*");

	EVALUATE_T_START
		Term = Term.Left( inNode->NodeGetToken()->mLexemeLen );
		Result = Term;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x10015370)
template<> struct FeastNode<114>
{
	DEF_ID			(114);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermCharacter");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("CHARACTER");
	DEF_REGEX		("'(\\\\.|[^\\\\'])+'");

	EVALUATE_T_START
		Term = Term.Mid( 1, inNode->NodeGetToken()->mLexemeLen - 2 );
		FName Name = FName( *Term, FNAME_Find );
		NOTE(debugf(TEXT("Searching for name: '%s'  %s"), *Term, (Name!=NAME_None) ? TEXT("Found") : TEXT("Not Found") ));
		Result = Name;
		return (Name != NAME_None) ? true : false;
	EVALUATE_T_END
};

// (CE UI.dll 0x100360d0)
template<> struct FeastNode<121>
{
	DEF_ID			(121);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprField");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("postfix_expr:1 '.' IDENTIFIER:2");

	EVALUATE_NT_START(2)
		UComponent* C;
		FString Name;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprField: Invalid component")); return false; }
		if( !Operands[1].AsString(Name) ){ debugf(NAME_Warning, TEXT("ExprField: Invalid name")); return false; }
		Result = C->FindLooseComponent( uiName(Name) );
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10034c70)
template<> struct FeastNode<132>
{
	DEF_ID			(132);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermString");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("STRING");
	DEF_REGEX		("\\\"(\\\\.|[^\\\\\"])*\\\"");

	EVALUATE_T_START
		Term = Term.Mid( 1, inNode->NodeGetToken()->mLexemeLen - 2 );
		Result = Term;
		return true;
	EVALUATE_T_END
};

// (CE UI.dll 0x100362e0) The owner's parent ("Parent") and Name: that container's nearest container named Name.
template<> struct FeastNode<140>
{
	DEF_ID			(140);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("ExprParentNamed");
	DEF_RULE		("postfix_expr");
	DEF_PRODUCTION	("PARENT:1 '<' IDENTIFIER:2 '>'");

	EVALUATE_NT_START(2)
		UComponent* C;
		FString Name;
		if( !Operands[0].AsComponent(C) ){ debugf(NAME_Warning, TEXT("ExprParentNamed: Invalid component")); return false; }
		if( !Operands[1].AsString(Name) ){ debugf(NAME_Warning, TEXT("ExprParentNamed: Invalid name")); return false; }
		Result = (UComponent*)C->GetParentNamed( uiName(Name) );
		return true;
	EVALUATE_NT_END
};

// (CE UI.dll 0x10015640)
template<> struct FeastNode<148>
{
	DEF_ID			(148);
	DEF_TYPE		(NT_Token | NT_Terminal);
	DEF_PRIORITY	(1);
	DEF_NAME		("TermFloat");
	DEF_RULE		("primary_expr");
	DEF_PRODUCTION	("FLOAT");
	DEF_REGEX		("([0-9]+[Ee][\\+\\-]?[0-9]+)|([0-9]*\\.[0-9]+([Ee][\\+\\-]?[0-9]+)?)|([0-9]+\\.[0-9]*([Ee][\\+\\-]?[0-9]+)?)");

	EVALUATE_T_START
		Term = Term.Left( inNode->NodeGetToken()->mLexemeLen );
		Result = appAtof( *Term );
		return true;
	EVALUATE_T_END
};

/*----------------------------------------------------------------------------
	Structural nodes.
----------------------------------------------------------------------------*/

UI_STRUCTURE_NODE(	169,	"start",		"expr"				)
UI_STRUCTURE_NODE(	170,	"primary_expr",	"integer"			)
UI_STRUCTURE_NODE(	171,	"primary_expr",	"'(' expr:1 ')'"	)
UI_STRUCTURE_NODE(	172,	"postfix_expr",	"primary_expr"		)
UI_STRUCTURE_NODE(	173,	"unary_expr",	"postfix_expr"		)
UI_STRUCTURE_NODE(	174,	"mul_expr",		"unary_expr"		)
UI_STRUCTURE_NODE(	175,	"add_expr",		"mul_expr"			)
UI_STRUCTURE_NODE(	176,	"rel_expr",		"add_expr"			)
UI_STRUCTURE_NODE(	177,	"equal_expr",	"rel_expr"			)
UI_STRUCTURE_NODE(	178,	"land_expr",	"equal_expr"		)
UI_STRUCTURE_NODE(	179,	"lor_expr",		"land_expr"			)
UI_STRUCTURE_NODE(	180,	"expr",			"lor_expr"			)

/*----------------------------------------------------------------------------
	Operators.
----------------------------------------------------------------------------*/

// (CE UI.dll 0x10016dd0)
template<> struct FeastNode<187>
{
	DEF_ID			(187);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("Neg");
	DEF_RULE		("unary_expr");
	DEF_PRODUCTION	("'-' mul_expr:1");

	EVALUATE_NT_START(1)
		bool b;		if( Operands[0].AsBool(b)  ){ Result = !b; return true; }
		INT i;		if( Operands[0].AsInt(i)   ){ Result = -i; return true; }
		FLOAT f;	if( Operands[0].AsFloat(f) ){ Result = -f; return true; }
	EVALUATE_NT_END
};

// (CE UI.dll 0x10017000)
template<> struct FeastNode<201>
{
	DEF_ID			(201);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("Add");
	DEF_RULE		("add_expr");
	DEF_PRODUCTION	("add_expr:1 '+' mul_expr:2");

	EVALUATE_NT_START(2)
		FLOAT f0,f1; if( Operands[0].AsFloat(f0) && Operands[1].AsFloat(f1) ){ Result = (f0 + f1); return true; }
	EVALUATE_NT_END
};

// (CE UI.dll 0x100171e0)
template<> struct FeastNode<213>
{
	DEF_ID			(213);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("Sub");
	DEF_RULE		("add_expr");
	DEF_PRODUCTION	("add_expr:1 '-' mul_expr:2");

	EVALUATE_NT_START(2)
		FLOAT f0,f1; if( Operands[0].AsFloat(f0) && Operands[1].AsFloat(f1) ){ Result = (f0 - f1); return true; }
	EVALUATE_NT_END
};

// (CE UI.dll 0x100173c0)
template<> struct FeastNode<225>
{
	DEF_ID			(225);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("Mul");
	DEF_RULE		("mul_expr");
	DEF_PRODUCTION	("mul_expr:1 '*' unary_expr:2");

	EVALUATE_NT_START(2)
		FLOAT f0,f1; if( Operands[0].AsFloat(f0) && Operands[1].AsFloat(f1) ){ Result = (f0 * f1); return true; }
	EVALUATE_NT_END
};

// (CE UI.dll 0x1002a3d0)
template<> struct FeastNode<237>
{
	DEF_ID			(237);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("Div");
	DEF_RULE		("mul_expr");
	DEF_PRODUCTION	("mul_expr:1 '/' unary_expr:2");

	EVALUATE_NT_START(2)
		INT i0,i1;		if( Operands[0].AsInt(i0)   && Operands[1].AsInt(i1)   && i1 != 0             ){ Result = i0 / i1; return true; }
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0) && Operands[1].AsFloat(f1) && fabsf(f1) > EPSILON ){ Result = f0 / f1; return true; }
	EVALUATE_NT_END
};

// (CE UI.dll 0x1002a5d0)
template<> struct FeastNode<250>
{
	DEF_ID			(250);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("Mod");
	DEF_RULE		("mul_expr");
	DEF_PRODUCTION	("mul_expr:1 '%' unary_expr:2");

	EVALUATE_NT_START(2)
		INT i0,i1;		if( Operands[0].AsInt(i0)   && Operands[1].AsInt(i1)   && i1 != 0             ){ Result = (i0 % i1);		return true; }
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0) && Operands[1].AsFloat(f1) && fabsf(f1) > EPSILON ){ Result = fmodf(f0, f1);	return true; }
	EVALUATE_NT_END
};

// (CE UI.dll 0x10034de0)
template<> struct FeastNode<263>
{
	DEF_ID			(263);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("CmpLT");
	DEF_RULE		("rel_expr");
	DEF_PRODUCTION	("rel_expr:1 '<' add_expr:2");

	EVALUATE_NT_START(2)
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0)  && Operands[1].AsFloat(f1)  ){ Result = (f0 < f1);					return true; }
		FString s0,s1;	if( Operands[0].AsString(s0) && Operands[1].AsString(s1) ){ Result = appStrcmp( *s0, *s1 )<0;	return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<278>
{
	DEF_ID			(278);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("CmpGT");
	DEF_RULE		("rel_expr");
	DEF_PRODUCTION	("rel_expr:1 '>' add_expr:2");

	EVALUATE_NT_START(2)
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0)  && Operands[1].AsFloat(f1)  ){ Result = (f0 > f1);					return true; }
		FString s0,s1;	if( Operands[0].AsString(s0) && Operands[1].AsString(s1) ){ Result = appStrcmp( *s0, *s1 )>0;	return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<291>
{
	DEF_ID			(291);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("CmpLE");
	DEF_RULE		("rel_expr");
	DEF_PRODUCTION	("rel_expr:1 \"<=\" add_expr:2");

	EVALUATE_NT_START(2)
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0)  && Operands[1].AsFloat(f1)  ){ Result = (f0 <= f1);				return true; }
		FString s0,s1;	if( Operands[0].AsString(s0) && Operands[1].AsString(s1) ){ Result = appStrcmp( *s0, *s1 )<=0;	return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<304>
{
	DEF_ID			(304);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("CmpGE");
	DEF_RULE		("rel_expr");
	DEF_PRODUCTION	("rel_expr:1 \">=\" add_expr:2");

	EVALUATE_NT_START(2)
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0)  && Operands[1].AsFloat(f1)  ){ Result = (f0 >= f1);				return true; }
		FString s0,s1;	if( Operands[0].AsString(s0) && Operands[1].AsString(s1) ){ Result = appStrcmp( *s0, *s1 )>=0;	return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<317>
{
	DEF_ID			(317);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("CmpEQ");
	DEF_RULE		("equal_expr");
	DEF_PRODUCTION	("equal_expr:1 \"==\" rel_expr:2");

	EVALUATE_NT_START(2)
		bool b0,b1;		if( Operands[0].AsBool(b0)   && Operands[1].AsBool(b1)   ){ Result = (b0 == b1);				return true; }
		INT i0,i1;		if( Operands[0].AsInt(i0)	 && Operands[1].AsInt(i1)	 ){ Result = (i0 == i1);				return true; }
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0)  && Operands[1].AsFloat(f1)  ){ Result = fabsf(f0-f1) < EPSILON;	return true; }
		FString s0,s1;	if( Operands[0].AsString(s0) && Operands[1].AsString(s1) ){ Result = appStrcmp( *s0, *s1 )==0;	return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<332>
{
	DEF_ID			(332);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("CmpNE");
	DEF_RULE		("equal_expr");
	DEF_PRODUCTION	("equal_expr:1 \"!=\" rel_expr:2");

	EVALUATE_NT_START(2)
		bool b0,b1;		if( Operands[0].AsBool(b0)   && Operands[1].AsBool(b1)   ){ Result = (b0 != b1);				return true; }
		INT i0,i1;		if( Operands[0].AsInt(i0)	 && Operands[1].AsInt(i1)	 ){ Result = (i0 != i1);				return true; }
		FLOAT f0,f1;	if( Operands[0].AsFloat(f0)  && Operands[1].AsFloat(f1)  ){ Result = fabsf(f0-f1) >= EPSILON;	return true; }
		FString s0,s1;	if( Operands[0].AsString(s0) && Operands[1].AsString(s1) ){ Result = appStrcmp( *s0, *s1 )!=0;	return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<347>
{
	DEF_ID			(347);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("LAnd");
	DEF_RULE		("land_expr");
	DEF_PRODUCTION	("land_expr:1 \"&&\" equal_expr:2");

	EVALUATE_NT_START(2)
		bool b0,b1; if( Operands[0].AsBool(b0) && Operands[1].AsBool(b1) ){ Result = (b0 && b1); return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<359>
{
	DEF_ID			(359);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("LOr");
	DEF_RULE		("lor_expr");
	DEF_PRODUCTION	("lor_expr:1 \"||\" land_expr:2");

	EVALUATE_NT_START(2)
		bool b0,b1; if( Operands[0].AsBool(b0) && Operands[1].AsBool(b1) ){ Result = (b0 || b1); return true; }
	EVALUATE_NT_END
};

template<> struct FeastNode<371>
{
	DEF_ID			(371);
	DEF_TYPE		(NT_NonTerminal);
	DEF_NAME		("LNot");
	DEF_RULE		("unary_expr");
	DEF_PRODUCTION	("'!' mul_expr:1");

	EVALUATE_NT_START(1)
		bool b; if( Operands[0].AsBool(b) ){ Result = !b; return true; }
	EVALUATE_NT_END
};

#undef UI_STRUCTURE_NODE
#undef UI_TOKEN_NODE
#endif

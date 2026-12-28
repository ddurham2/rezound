// Tests for src/misc: CPath, endian_util.h, and string_to_anytype()/anytype_to_string()
// (CNestedDataFile/anytype.h).  The anytype functions read and write every value in registry.dat and the presets files.  They were a
// specialization per type built on iostreams; now they are one template built on
// std::from_chars/to_chars.  The old specializations are kept here as the reference:
// formatting must give exactly the same text, and parsing the same value.

#include "../../../config/common.h"

#include "gtest/gtest.h"

#include <climits>
#include <cmath>
#include <random>
#include <sstream>
#include <string>
#include <vector>

#include <fstream>
#include <filesystem>

#include <istring>
#include <CPath.h>
#include <endian_util.h>
#include <CNestedDataFile/CNestedDataFile.h> // for anytype, which the old format still uses (src/deprecated)
#include <config/CConfigFile.h>
#include "../CSound_defs.h"
#include "../mypopen.h"
#include "../CMacroRecorder.h"

namespace old_anytype {
#define NO_LOCALE(stream) stream.imbue(std::locale::classic());
template<typename Type> Type old_string_to_anytype(const string &str,Type &ret);
template<typename Type> const string old_anytype_to_string(const Type &any);
// verbatim from anytype.h before it became a template
template<> char old_string_to_anytype<char>(const string &str,char &ret)                             { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> unsigned char old_string_to_anytype<unsigned char>(const string &str,unsigned char &ret)           { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> short old_string_to_anytype<short>(const string &str,short &ret)                           { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> unsigned short old_string_to_anytype<unsigned short>(const string &str,unsigned short &ret)         { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> int old_string_to_anytype<int>(const string &str,int &ret)                               { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> unsigned int old_string_to_anytype<unsigned int>(const string &str,unsigned int &ret)             { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> long old_string_to_anytype<long>(const string &str,long &ret)                             { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> unsigned long old_string_to_anytype<unsigned long>(const string &str,unsigned long &ret)           { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> long long old_string_to_anytype<long long>(const string &str,long long &ret)                   { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> unsigned long long old_string_to_anytype<unsigned long long>(const string &str,unsigned long long &ret) { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0; ss >> ret; return ret; }
template<> float old_string_to_anytype<float>(const string &str,float &ret)                           { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0.0f; if(str=="inf") ret=INFINITY; else if(str=="-inf") ret=-INFINITY; else ss >> ret; return ret; }
template<> double old_string_to_anytype<double>(const string &str,double &ret)                         { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0.0; if(str=="inf") ret=INFINITY; else if(str=="-inf") ret=-INFINITY; else ss >> ret; return ret; }
template<> long double old_string_to_anytype<long double>(const string &str,long double &ret)               { istringstream ss(s2at::remove_surrounding_quotes(str)); NO_LOCALE(ss) ret=0.0; if(str=="inf") ret=INFINITY; else if(str=="-inf") ret=-INFINITY; else ss >> ret; return ret; }
template<> const string old_anytype_to_string<char>(const char &any)               { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<unsigned char>(const unsigned char &any)      { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<short>(const short &any)              { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<unsigned short>(const unsigned short &any)     { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<int>(const int &any)                { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<unsigned int>(const unsigned int &any)       { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<long>(const long &any)               { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<unsigned long>(const unsigned long &any)      { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<long long>(const long long &any)          { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<unsigned long long>(const unsigned long long &any) { ostringstream ss; NO_LOCALE(ss) ss << any; return ss.str(); }
template<> const string old_anytype_to_string<float>(const float &any)              { if(std::isnan(any)) return "0"; else if(std::isinf(any) && any > 0) return "inf"; else if(std::isinf(any) && any < 0) return "-inf"; else { ostringstream ss; NO_LOCALE(ss) if(any>999999.0) {ss.setf(ios::scientific); ss.width(0); ss.precision(12); ss.fill(' '); } else {ss.setf(ios::fixed); ss.precision(6); ss.fill(' '); } ss << any; return istring(ss.str()).trim(); } }
template<> const string old_anytype_to_string<double>(const double &any)             { if(std::isnan(any)) return "0"; else if(std::isinf(any) && any > 0) return "inf"; else if(std::isinf(any) && any < 0) return "-inf"; else { ostringstream ss; NO_LOCALE(ss) if(any>999999.0) {ss.setf(ios::scientific); ss.width(0); ss.precision(12); ss.fill(' '); } else {ss.setf(ios::fixed); ss.precision(6); ss.fill(' '); } ss << any; return istring(ss.str()).trim(); } }
template<> const string old_anytype_to_string<long double>(const long double &any)        { if(std::isnan(any)) return "0"; else if(std::isinf(any) && any > 0) return "inf"; else if(std::isinf(any) && any < 0) return "-inf"; else { ostringstream ss; NO_LOCALE(ss) if(any>999999.0) {ss.setf(ios::scientific); ss.width(0); ss.precision(12); ss.fill(' '); } else {ss.setf(ios::fixed); ss.precision(6); ss.fill(' '); } ss << any; return istring(ss.str()).trim(); } }
#undef NO_LOCALE
}

namespace {

using old_anytype::old_string_to_anytype;
using old_anytype::old_anytype_to_string;

template<typename Type> std::vector<Type> integerSamples()
{
	std::vector<Type> v={0,1,2,9,10,99,100,127,(Type)255,numeric_limits<Type>::max(),numeric_limits<Type>::min(),(Type)(numeric_limits<Type>::max()-1)};
	if constexpr(std::is_signed_v<Type>)
		v.insert(v.end(),{-1,-2,-10,-99,-100,-128,(Type)(numeric_limits<Type>::min()+1)});
	std::mt19937_64 rng(42);
	for(int t=0;t<20000;t++)
		v.push_back((Type)rng());
	return v;
}

template<typename Type> std::vector<Type> floatSamples()
{
	std::vector<Type> v={0,(Type)-0.0,1,-1,(Type)0.5,(Type)0.1,(Type)-0.1,(Type)1e-7,(Type)5e-7,(Type)4.9999995e-7,(Type)999999,(Type)999999.4,(Type)999999.6,(Type)1000000,(Type)1e7,(Type)1.5e30,(Type)-1e7,(Type)-123456789.25,
		(Type)44100,(Type)0.25,(Type)3.14159265358979,numeric_limits<Type>::max(),numeric_limits<Type>::lowest(),numeric_limits<Type>::min(),numeric_limits<Type>::denorm_min(),
		numeric_limits<Type>::infinity(),-numeric_limits<Type>::infinity(),numeric_limits<Type>::quiet_NaN()};
	std::mt19937_64 rng(7);
	std::uniform_real_distribution<double> unit(-1,1);
	std::uniform_int_distribution<int> exponent(-12,12);
	for(int t=0;t<20000;t++)
		v.push_back((Type)(unit(rng)*std::pow(10.0,exponent(rng))));
	for(int t=-2000;t<=2000;t++) // values that round at the 6th decimal place
		v.push_back((Type)(t*0.0000005));
	return v;
}

template<typename Type> void expectSameText(const std::vector<Type> &values)
{
	int bad=0;
	for(const Type v : values)
	{
		const string got=anytype_to_string<Type>(v);
		const string want=old_anytype_to_string<Type>(v);
		if(got!=want && bad++<5)
			ADD_FAILURE() << "formatting " << want << ": got '" << got << "'";
	}
	EXPECT_EQ(bad,0);
}

// every value formatted by the old code must parse back to what the old code parsed
template<typename Type> void expectSameValue(const std::vector<string> &texts)
{
	int bad=0;
	for(const string &s : texts)
	{
		Type got,want;
		string_to_anytype<Type>(s,got);
		old_string_to_anytype<Type>(s,want);
		const bool same= (std::isnan((double)got) && std::isnan((double)want)) || got==want;
		if(!same && bad++<5)
			ADD_FAILURE() << "parsing '" << s << "': got " << +got << ", the old code gave " << +want;
	}
	EXPECT_EQ(bad,0);
}

template<typename Type> std::vector<string> textsOf(const std::vector<Type> &values)
{
	std::vector<string> texts;
	for(const Type v : values)
		texts.push_back(old_anytype_to_string<Type>(v));
	return texts;
}

// text a person might have typed into registry.dat
const std::vector<string> handTyped={"0","42","-42"," 7","+7","\"12\"","3.5","-0.25","1e3","1.5E-3",".5","-.5","12abc","","abc","inf","-inf"};

template<typename Type> void checkInteger()
{
	const auto values=integerSamples<Type>();
	expectSameText(values);
	expectSameValue<Type>(textsOf(values));
	std::vector<string> typed;
	for(const string &s : handTyped)
	{
		if(s.find_first_of(".eE")==string::npos && s!="inf" && s!="-inf") // the old code read "3.5" as 3 and the new code as 0; neither is written by anytype_to_string
			typed.push_back(s);
	}
	expectSameValue<Type>(typed);
}

template<typename Type> void checkFloat()
{
	const auto values=floatSamples<Type>();
	expectSameText(values);
	std::vector<string> texts=textsOf(values);
	texts.insert(texts.end(),handTyped.begin(),handTyped.end());
	// the old code read "12abc" as 12 and "abc" as 0; from_chars agrees
	expectSameValue<Type>(texts);
}

TEST(AnyType, IntegersMatchTheOldCode)
{
	checkInteger<short>();
	checkInteger<unsigned short>();
	checkInteger<int>();
	checkInteger<unsigned int>();
	checkInteger<long>();
	checkInteger<unsigned long>();
	checkInteger<long long>();
	checkInteger<unsigned long long>();
}

TEST(AnyType, FloatingPointMatchesTheOldCode)
{
	checkFloat<float>();
	checkFloat<double>();
	checkFloat<long double>();
}

TEST(AnyType, IntegerEdgeCasesParseLikeAnIstream)
{
	int i;
	EXPECT_EQ(string_to_anytype<int>("99999999999",i),INT_MAX);
	EXPECT_EQ(string_to_anytype<int>("-99999999999",i),INT_MIN);
	unsigned u;
	EXPECT_EQ(string_to_anytype<unsigned>("-1",u),(unsigned)-1);
	EXPECT_EQ(string_to_anytype<unsigned>("-1",u),old_string_to_anytype<unsigned>("-1",u));
	EXPECT_EQ(string_to_anytype<int>("  -5",i),-5);
}

TEST(AnyType, CharsAreSingleCharacters)
{
	char c;
	EXPECT_EQ(anytype_to_string<char>('x'),old_anytype_to_string<char>('x'));
	EXPECT_EQ(string_to_anytype<char>(" x",c),old_string_to_anytype<char>(" x",c));
	EXPECT_EQ(string_to_anytype<char>("7",c),'7');
	unsigned char uc;
	EXPECT_EQ(string_to_anytype<unsigned char>("\"q\"",uc),old_string_to_anytype<unsigned char>("\"q\"",uc));
}

TEST(AnyType, StringsBoolsAndVectors)
{
	string s;
	EXPECT_EQ(anytype_to_string<string>("a \"quote\"\\ and\nnewline"),"\"a \\\"quote\\\"\\\\ and\\nnewline\"");
	EXPECT_EQ(string_to_anytype<string>(anytype_to_string<string>("a \"quote\"\\ and\nnewline"),s),"a \"quote\"\\ and\nnewline");
	bool b;
	EXPECT_EQ(anytype_to_string<bool>(true),"true");
	EXPECT_TRUE(string_to_anytype<bool>("\"true\"",b));
	EXPECT_FALSE(string_to_anytype<bool>("yes",b));

	const std::vector<double> v={1.5,-2,1e7};
	EXPECT_EQ(anytype_to_string(v),"{1.500000,-2.000000,1.000000000000e+07}");
	std::vector<double> back;
	string_to_anytype(anytype_to_string(v),back);
	EXPECT_EQ(back,v);
}

// --- CPath --------------------------------------------------------------

TEST(CPath, NameParts)
{
	EXPECT_EQ(CPath("/dir1/dir2/file.ext").extension(),"ext");
	EXPECT_EQ(CPath("/dir1/dir2.d/file").extension(),"");
	EXPECT_EQ(CPath("file.tar.gz").extension(),"gz");
	EXPECT_EQ(CPath("/dir1/dir2/file.ext").dirName(),"/dir1/dir2");
	EXPECT_EQ(CPath("file").dirName(),".");
	EXPECT_EQ(CPath("/dir1/dir2/").dirName(),"/dir1");
	EXPECT_EQ(CPath("/dir1/dir2/file.ext").baseName(),"file.ext");
	EXPECT_EQ(CPath("/dir1/dir2/").baseName(),"dir2");
}

TEST(CPath, FileInformation)
{
	namespace fs=std::filesystem;
	const fs::path dir=fs::temp_directory_path()/("rezound_cpath_test_"+std::to_string(getpid()));
	fs::create_directories(dir);
	const string file=(dir/"data.bin").string();
	{
		std::ofstream f(file,std::ios::binary);
		f << string(1234,'x');
	}
	fs::create_symlink(file,dir/"link");

	const CPath p(file);
	EXPECT_TRUE(p.exists());
	EXPECT_TRUE(p.isRegularFile());
	EXPECT_FALSE(p.isDirectory());
	EXPECT_FALSE(p.isDevice());
	EXPECT_FALSE(p.isLink());
	EXPECT_EQ(p.getSize(),1234);
	EXPECT_EQ(p.realPath(),fs::canonical(file).string());

	EXPECT_TRUE(CPath((dir/"link").string()).isLink());
	EXPECT_TRUE(CPath((dir/"link").string()).isRegularFile()); // follows the link
	EXPECT_TRUE(CPath(dir.string()).isDirectory());
	EXPECT_TRUE(CPath("/dev/null").isDevice());

	const CPath missing((dir/"missing").string());
	EXPECT_FALSE(missing.exists());
	EXPECT_EQ(missing.getSize(false),0);
	EXPECT_THROW(missing.getSize(),runtime_error);
	EXPECT_EQ(missing.realPath(),"");
	EXPECT_TRUE(missing.touch());
	EXPECT_TRUE(CPath((dir/"missing").string()).exists());

	const CPath copy=p; // copies used to free the same buffer twice
	EXPECT_STREQ(copy.getPath(),file.c_str());

	fs::remove_all(dir);
}

TEST(CPath, WhichSearchesPath)
{
	const string sh=CPath::which("sh");
	ASSERT_FALSE(sh.empty());
	EXPECT_EQ(access(sh.c_str(),X_OK),0);
	EXPECT_EQ(CPath::which("no-such-program-rezound"),"");
	EXPECT_EQ(CPath::which("it's quoted"),""); // was passed to a shell
}

// --- endian_util.h ------------------------------------------------------

TEST(EndianUtil, SwapsAnySize)
{
	EXPECT_EQ(swap_endian((uint16_t)0x1234),0x3412);
	EXPECT_EQ(swap_endian((uint32_t)0x12345678),0x78563412u);
	EXPECT_EQ(swap_endian((uint64_t)0x0102030405060708ull),0x0807060504030201ull);
	EXPECT_EQ(swap_endian(swap_endian(-1.5f)),-1.5f);

	int24_t v{};
	v.data[0]=1; v.data[1]=2; v.data[2]=3;
	swap_endian(&v); // 3 bytes: the old generic implementation left these unchanged
	EXPECT_EQ(v.data[0],3);
	EXPECT_EQ(v.data[1],2);
	EXPECT_EQ(v.data[2],1);

	uint16_t many[3]={0x0102,0x0304,0x0506};
	swap_endian_many(many,3);
	EXPECT_EQ(many[2],0x0605);
}

TEST(EndianUtil, ConvertsToAndFromTheHostsEndian)
{
	const uint32_t le=0x12345678;
	uint32_t bytes;
	memcpy(&bytes,"\x78\x56\x34\x12",4); // 0x12345678 stored little-endian
	EXPECT_EQ(lethe(bytes),le);
	memcpy(&bytes,"\x12\x34\x56\x78",4); // 0x12345678 stored big-endian
	EXPECT_EQ(bethe(bytes),le);
	uint32_t x=le;
	hetbe(&x); // in place
	EXPECT_EQ(memcmp(&x,"\x12\x34\x56\x78",4),0);
	EXPECT_EQ(hetle(le),lethe(le));
}

} // namespace

// --- mypopen ---

static string readAll(FILE *f)
{
	string out;
	char buf[256];
	size_t n;
	while((n=fread(buf,1,sizeof(buf),f))>0)
		out.append(buf,n);
	return out;
}

TEST(MyPopen, ReadsStdoutAndStderrSeparately)
{
	FILE *err=nullptr;
	FILE *out=mypopen("echo to-stdout; echo to-stderr 1>&2","r",&err);
	ASSERT_NE(out,nullptr);
	ASSERT_NE(err,nullptr);
	EXPECT_EQ(readAll(out),"to-stdout\n");
	EXPECT_EQ(readAll(err),"to-stderr\n");
	EXPECT_EQ(mypclose(out),0);
}

TEST(MyPopen, WritesToTheCommandsStdin)
{
	const string file=(std::filesystem::temp_directory_path()/("rezound_mypopen_"+istring(getpid()))).string();
	FILE *in=mypopen(("cat > '"+file+"'").c_str(),"w");
	ASSERT_NE(in,nullptr);
	fputs("piped data\n",in);
	EXPECT_EQ(mypclose(in),0); // waits for the command to finish

	std::ifstream f(file);
	string line;
	std::getline(f,line);
	EXPECT_EQ(line,"piped data");
	std::filesystem::remove(file);
}

TEST(MacroRecorder, MacroNamesHasNoDuplicates)
{
	const string filename=(std::filesystem::temp_directory_path()/("rezound_macros_"+istring(getpid())+".json")).string();
	{
		CConfigFile file(filename);
		// "a" is listed but has no definition, so startRecording() doesn't remove it first
		file.edit().set<vector<string> >("MacroNames",{"a","b"});

		CMacroRecorder recorder;
		recorder.startRecording(&file,"a");
		recorder.actionCount=1; // as if an action had been recorded
		recorder.stopRecording();

		EXPECT_EQ(file.get<vector<string> >("MacroNames",{}),(vector<string>{"a","b"}));
		EXPECT_EQ(CConfigFile(filename).get<vector<string> >("MacroNames",{}),(vector<string>{"a","b"})); // and saved
	}
	std::filesystem::remove(filename);
}

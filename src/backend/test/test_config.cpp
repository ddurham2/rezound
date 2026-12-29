// Tests for src/misc/config (CDataTree, CConfigFile) and the converter from the old format in src/deprecated

#include "../../../config/common.h"

#include "gtest/gtest.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <signal.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#include <config/CDataTree.h>
#include <config/CConfigFile.h>
#include <convertLegacyConfig.h>

#include "../CGraphParamValueNode.h"
#include "../ALFO.h"

namespace
{
	namespace fs=std::filesystem;

	class TempDir
	{
	public:
		TempDir()
		{
			char tmpl[]="/tmp/rezound_config_test_XXXXXX";
			path=mkdtemp(tmpl);
		}
		~TempDir()
		{
			std::error_code ec;
			fs::remove_all(path,ec);
		}
		const string file(const string &name) const { return (path/name).string(); }
		fs::path path;
	};

	const string readAll(const string &filename)
	{
		std::ifstream in(filename);
		std::ostringstream s;
		s<<in.rdbuf();
		return s.str();
	}

	void writeAll(const string &filename,const string &text)
	{
		std::ofstream(filename)<<text;
	}

	// a type that stores itself as a scope
	struct Point
	{
		int x=0,y=0;
		void writeToFile(CDataTree *f,const string &key) const { f->set<int>(key DOT "x",x); f->set<int>(key DOT "y",y); }
		void readFromFile(const CDataTree *f,const string &key) { x=f->get<int>(key DOT "x",0); y=f->get<int>(key DOT "y",0); }
	};
}

TEST(DataTree,get_returns_the_default_when_missing_or_of_another_type)
{
	CDataTree t;
	t.set<int>("a" DOT "b",5);
	t.set<string>("s","text");
	t.set<bool>("flag",true);

	EXPECT_EQ(t.get<int>("a" DOT "b",-1),5);
	EXPECT_EQ(t.get<int>("a" DOT "missing",-1),-1);
	EXPECT_EQ(t.get<int>("a",-1),-1);			// a scope
	EXPECT_EQ(t.get<int>("s",-1),-1);			// a string
	EXPECT_EQ(t.get<string>("a" DOT "b","def"),"def");	// a number
	EXPECT_EQ(t.get<bool>("a" DOT "b",false),false);	// numbers aren't bools
	EXPECT_EQ(t.get<bool>("flag",false),true);
	EXPECT_EQ(t.get<string>("s",{}),"text");
	EXPECT_EQ(t.get<int>("s" DOT "deeper",7),7);		// a path through a value
}

TEST(DataTree,require_throws_naming_the_key_and_source)
{
	CDataTree t;
	t.setSourceName("some.json");
	t.set<int>("a",5);
	EXPECT_EQ(t.require<int>("a"),5);
	try
	{
		t.require<int>("b" DOT "c");
		FAIL();
	}
	catch(const runtime_error &e)
	{
		EXPECT_NE(string(e.what()).find("some.json"),string::npos) << e.what();
		EXPECT_NE(string(e.what()).find("'b|c' does not exist"),string::npos) << e.what();
	}
	try
	{
		t.require<string>("a");
		FAIL();
	}
	catch(const runtime_error &e)
	{
		EXPECT_NE(string(e.what()).find("'a' is not a string"),string::npos) << e.what();
	}
}

TEST(DataTree,numbers_convert_between_types_within_range)
{
	CDataTree t;
	t.set<double>("d",2.75);
	t.set<int>("i",-3);
	t.set<unsigned>("u",4000000000u);
	EXPECT_EQ(t.get<int>("d",0),2);			// truncated, as a cast would
	EXPECT_DOUBLE_EQ(t.get<double>("i",0),-3.0);
	EXPECT_EQ(t.get<unsigned>("i",9),9u);		// negative for an unsigned type
	EXPECT_EQ(t.get<int>("u",9),9);			// too large for int
	EXPECT_EQ(t.get<unsigned>("u",0),4000000000u);
	EXPECT_EQ(t.get<int64_t>("u",0),4000000000);

	// JSON has no NaN or infinity
	t.set<double>("inf",INFINITY);
	t.set<double>("nan",NAN);
	EXPECT_EQ(t.get<double>("inf",0),numeric_limits<double>::max());
	EXPECT_EQ(t.get<double>("nan",1),0.0);
}

TEST(DataTree,set_replaces_values_and_scopes_and_remove_deletes)
{
	CDataTree t;
	t.set<int>("a",1);
	t.set<int>("a" DOT "b",2);	// a value in the way becomes a scope
	EXPECT_EQ(t.exists("a"),CDataTree::ktScope);
	EXPECT_EQ(t.get<int>("a" DOT "b",0),2);
	t.set<string>("a","x");		// and a scope becomes a value
	EXPECT_EQ(t.exists("a"),CDataTree::ktValue);
	EXPECT_EQ(t.exists("a" DOT "b"),CDataTree::ktNotExists);

	t.set("lit","a string literal");
	EXPECT_EQ(t.get<string>("lit",{}),"a string literal");

	t.set<int>("s" DOT "1",1);
	t.set<int>("s" DOT "2",2);
	t.remove("s" DOT "1");
	EXPECT_EQ(t.childKeys("s"),vector<string>({"2"}));
	t.remove("s");
	EXPECT_EQ(t.exists("s"),CDataTree::ktNotExists);
	t.remove("not" DOT "there"); // nothing happens
}

TEST(DataTree,keys_ignore_empty_parts)
{ // code builds keys as prefix DOT name, with an empty prefix at the top
	CDataTree t;
	t.set<int>("" DOT "a" DOT "b",1);
	EXPECT_EQ(t.get<int>("a" DOT "b",0),1);
	EXPECT_EQ(t.childKeys(""),vector<string>({"a"}));
}

TEST(DataTree,child_keys_are_sorted)
{
	CDataTree t;
	t.set<int>("p" DOT "zeta",1);
	t.set<int>("p" DOT "Alpha",1);
	t.set<int>("p" DOT "beta" DOT "x",1);
	EXPECT_EQ(t.childKeys("p"),vector<string>({"Alpha","beta","zeta"}));
	EXPECT_TRUE(t.childKeys("p" DOT "zeta").empty());
	EXPECT_TRUE(t.childKeys("nothing").empty());
}

TEST(DataTree,vectors_and_storable_types)
{
	CDataTree t;
	t.set<vector<string>>("names",{"a","b c"});
	t.set<vector<double>>("nums",{1.5,-2});
	EXPECT_EQ(t.get<vector<string>>("names",{}),vector<string>({"a","b c"}));
	EXPECT_EQ(t.get<vector<double>>("nums",{}),vector<double>({1.5,-2}));
	EXPECT_TRUE(t.get<vector<string>>("nums",{}).empty()); // a list of another type

	Point p; p.x=3; p.y=-4;
	t.set<Point>("pt",p);
	EXPECT_EQ(t.exists("pt"),CDataTree::ktScope);
	EXPECT_EQ(t.get<int>("pt" DOT "y",0),-4);
	const Point q=t.require<Point>("pt");
	EXPECT_EQ(q.x,3);
	EXPECT_EQ(q.y,-4);

	t.set<vector<Point>>("pts",{p,q});
	EXPECT_EQ(t.require<vector<Point>>("pts").size(),2u);

	const CGraphParamValueNodeList nodes={CGraphParamValueNode(0,0.25),CGraphParamValueNode(1,0.75)};
	t.set<CGraphParamValueNodeList>("curve",nodes);
	const CGraphParamValueNodeList back=t.require<CGraphParamValueNodeList>("curve");
	ASSERT_EQ(back.size(),2u);
	EXPECT_EQ(back[1].x,1.0);
	EXPECT_EQ(back[1].y,0.75);

	const CLFODescription lfo(2.5,1.25,90,3);
	t.set<CLFODescription>("lfo",lfo);
	const CLFODescription lfo2=t.require<CLFODescription>("lfo");
	EXPECT_EQ(lfo2.amp,2.5f);
	EXPECT_EQ(lfo2.freq,1.25f);
	EXPECT_EQ(lfo2.phase,90.0f);
	EXPECT_EQ(lfo2.LFOType,3u);
}

TEST(DataTree,fallback_is_read_when_a_key_is_missing)
{
	CDataTree defaults;
	defaults.set<string>("keys" DOT "Undo","ctrl+z");
	defaults.set<string>("keys" DOT "Redo","ctrl+y");

	CDataTree user;
	user.setFallback(&defaults);
	user.set<string>("keys" DOT "Undo","u");
	EXPECT_EQ(user.get<string>("keys" DOT "Undo",{}),"u");
	EXPECT_EQ(user.get<string>("keys" DOT "Redo",{}),"ctrl+y");
	EXPECT_EQ(user.exists("keys" DOT "Redo"),CDataTree::ktValue);
	user.set<int>("keys" DOT "Redo",1);
	EXPECT_EQ(user.get<string>("keys" DOT "Redo","x"),"x"); // present here but of another type: no fallback
}

TEST(DataTree,copy_to_and_from_a_key)
{
	CDataTree params;
	params.set<double>("Amount",0.5);
	params.set<string>("Mode","fast");

	CDataTree presets;
	params.copyTo(presets,"Gain" DOT "Loud");
	EXPECT_EQ(presets.get<double>("Gain" DOT "Loud" DOT "Amount",0),0.5);

	CDataTree back;
	back.set<int>("old",1);
	back.copyFrom(presets,"Gain" DOT "Loud");
	EXPECT_EQ(back.childKeys(""),vector<string>({"Amount","Mode"}));
	back.copyFrom(presets,"nothing");
	EXPECT_TRUE(back.childKeys("").empty());
}

TEST(DataTree,json_text)
{
	CDataTree t;
	t.set<int>("a" DOT "b",1);
	CDataTree u;
	u.fromJSON(t.toJSON());
	EXPECT_EQ(u.get<int>("a" DOT "b",0),1);

	u.fromJSON("// a comment\n{\"x\": [1, 2] /* another */}");
	EXPECT_EQ(u.get<vector<int>>("x",{}),vector<int>({1,2}));

	EXPECT_THROW(u.fromJSON("{\"x\": "),runtime_error);
	EXPECT_THROW(u.fromJSON("[1]"),runtime_error);
	EXPECT_EQ(u.get<vector<int>>("x",{}),vector<int>({1,2})); // unchanged by the failures
}



TEST(ConfigFile,writer_saves_when_destroyed)
{
	TempDir dir;
	const string name=dir.file("settings.json");
	{
		CConfigFile f(name);
		EXPECT_EQ(f.exists(""),CDataTree::ktScope);
		EXPECT_FALSE(fs::exists(name)); // a new file is only written when edited
		f.edit().set<int>("a" DOT "b",5);
		EXPECT_TRUE(fs::exists(name));
		{
			CConfigFile::Writer w=f.edit();
			w.set<string>("c","text");
			w.remove("a");
			EXPECT_EQ(f.get<string>("c",{}),"text"); // seen straight away
			EXPECT_EQ(CConfigFile(name).get<int>("a" DOT "b",0),5); // but not yet on disk
		}
		EXPECT_EQ(CConfigFile(name).get<string>("c",{}),"text");
		EXPECT_EQ(CConfigFile(name).exists("a"),CDataTree::ktNotExists);
	}
	EXPECT_FALSE(fs::exists(name+".tmp"));
}

TEST(ConfigFile,ignore_puts_back_the_old_contents)
{
	TempDir dir;
	const string name=dir.file("settings.json");
	CConfigFile f(name);
	f.edit().set<int>("keep",1);
	const string before=readAll(name);
	{
		CConfigFile::Writer w=f.edit();
		w.set<int>("keep",2);
		w.set<int>("new",3);
		w.ignore();
	}
	EXPECT_EQ(f.get<int>("keep",0),1);
	EXPECT_EQ(f.exists("new"),CDataTree::ktNotExists);
	EXPECT_EQ(readAll(name),before);
}

TEST(ConfigFile,commit_saves_now_and_throws_on_failure)
{
	TempDir dir;
	const string name=dir.file("settings.json");
	CConfigFile f(name);
	{
		CConfigFile::Writer w=f.edit();
		w.set<int>("a",1);
		w.commit();
		EXPECT_EQ(CConfigFile(name).get<int>("a",0),1);
		w.set<int>("a",2); // saved again by the destructor
		w.ignore();	   // ... unless ignored, which goes back to what was committed
	}
	EXPECT_EQ(f.get<int>("a",0),1);

	CConfigFile g(dir.file("no such folder")+"/settings.json");
	CConfigFile::Writer w=g.edit();
	w.set<int>("a",1);
	EXPECT_THROW(w.commit(),runtime_error);
	w.ignore();
}

TEST(ConfigFile,a_failed_save_in_the_destructor_goes_to_the_handler)
{
	TempDir dir;
	string message;
	CConfigFile::setSaveErrorHandler([&](const string &m) { message=m; });
	{
		CConfigFile g(dir.file("no such folder")+"/settings.json");
		g.edit().set<int>("a",1);
	}
	CConfigFile::setSaveErrorHandler(nullptr);
	EXPECT_NE(message.find("no such folder"),string::npos) << message;
}

TEST(ConfigFile,a_full_disk_leaves_the_old_file_whole)
{ // in a child process with a small file size limit, so that writing the new file fails part way
	TempDir dir;
	const string name=dir.file("presets.json");
	{
		CConfigFile f(name);
		f.edit().set<string>("old","contents");
	}
	const string before=readAll(name);

	const pid_t pid=fork();
	ASSERT_GE(pid,0);
	if(pid==0)
	{
		signal(SIGXFSZ,SIG_IGN);
		struct rlimit limit;
		limit.rlim_cur=limit.rlim_max=100;
		setrlimit(RLIMIT_FSIZE,&limit);

		CConfigFile f(name);
		CConfigFile::Writer w=f.edit();
		w.set<string>("big",string(10000,'x'));
		try
		{
			w.commit();
			_exit(1); // it should have failed
		}
		catch(const runtime_error &)
		{
			w.ignore();
			_exit(0);
		}
	}
	int status=0;
	waitpid(pid,&status,0);
	ASSERT_TRUE(WIFEXITED(status));
	EXPECT_EQ(WEXITSTATUS(status),0) << "the save didn't fail";
	EXPECT_EQ(readAll(name),before);
	EXPECT_FALSE(fs::exists(name+".tmp"));
}

TEST(ConfigFile,an_unparsable_file_throws)
{
	TempDir dir;
	const string name=dir.file("bad.json");
	writeAll(name,"{ \"a\": ");
	EXPECT_THROW(CConfigFile f(name),runtime_error);
	writeAll(name,"  \n");
	CConfigFile empty(name); // an empty file is an empty tree
	EXPECT_TRUE(empty.childKeys("").empty());
}

TEST(ConfigFile,fallback)
{
	TempDir dir;
	writeAll(dir.file("defaults.json"),"{\"k\": {\"a\": \"1\", \"b\": \"2\"}}");
	CConfigFile defaults(dir.file("defaults.json"));
	CConfigFile user(dir.file("user.json"));
	user.setFallback(&defaults);
	user.edit().set<string>("k" DOT "a","x");
	EXPECT_EQ(user.get<string>("k" DOT "a",{}),"x");
	EXPECT_EQ(user.get<string>("k" DOT "b",{}),"2");
	EXPECT_EQ(CConfigFile(dir.file("user.json")).exists("k" DOT "b"),CDataTree::ktNotExists); // the fallback isn't saved into the file
}



TEST(LegacyConversion,values_scopes_and_lists)
{
	const CDataTree t=convertLegacyConfigString(
		"i=5; neg=-7; d=2.500000; big=1.000000000000e+07; s=\"a \\\"quoted\\\" \\\\ line\\nnext\"; yes=true; no=false;\n"
		"list={1, 2.5, \"x,y}\", {3}};\n"
		"names={\"a\",\"b\"};\n"
		"Some\\ Scope { inner=1; Deeper { v=\"z\"; } }\n"
		"curve={\"0.000000|0.250000\",\"1.000000|0.750000\"};\n"
	);
	EXPECT_EQ(t.require<int>("i"),5);
	EXPECT_TRUE(t.json()["i"].is_number_integer());
	EXPECT_EQ(t.require<int>("neg"),-7);
	EXPECT_EQ(t.require<double>("d"),2.5);
	EXPECT_TRUE(t.json()["d"].is_number_float());
	EXPECT_EQ(t.require<double>("big"),1e7);
	EXPECT_EQ(t.require<string>("s"),"a \"quoted\" \\ line\nnext");
	EXPECT_EQ(t.require<bool>("yes"),true);
	EXPECT_EQ(t.require<bool>("no"),false);
	EXPECT_EQ(t.json()["list"].dump(),"[1,2.5,\"x,y}\",[3]]");
	EXPECT_EQ(t.require<vector<string>>("names"),vector<string>({"a","b"}));
	EXPECT_EQ(t.require<int>("Some Scope" DOT "inner"),1);
	EXPECT_EQ(t.require<string>("Some Scope" DOT "Deeper" DOT "v"),"z");

	const CGraphParamValueNodeList nodes=t.require<CGraphParamValueNodeList>("curve");
	ASSERT_EQ(nodes.size(),2u);
	EXPECT_EQ(nodes[0].y,0.25);
	EXPECT_EQ(nodes[1].x,1.0);
}

TEST(LegacyConversion,scopes_saved_inside_strings_become_scopes)
{ // how a macro kept an LFO parameter: the LFO's own scope as an escaped string
	const CDataTree t=convertLegacyConfigString(
		"Flange\\ LFO=\"amp=2.000000; freq=0.500000; phase=90.000000; type=1; \";\n"
		"notes=\"a = b;\";\n"	// looks a bit like one, but doesn't parse
		"plain=\"Sin Wave [ 0,1]\";\n"
	);
	EXPECT_EQ(t.exists("Flange LFO"),CDataTree::ktScope);
	EXPECT_EQ(t.require<double>("Flange LFO" DOT "freq"),0.5);
	EXPECT_EQ(t.require<string>("notes"),"a = b;");
	EXPECT_EQ(t.require<string>("plain"),"Sin Wave [ 0,1]");
}

TEST(LegacyConversion,a_syntax_error_throws)
{
	EXPECT_THROW(convertLegacyConfigString("a=;; {"),runtime_error);
}

TEST(LegacyConversion,registry_keys_move_to_Qt)
{
	CDataTree r;
	r.fromJSON(R"({
		"FOX": { "snapToCues": false, "showTimeUnits": [true,true,false], "WindowDimensions": { "Gain_W": 290 } },
		"Qt4": { "mainWindowDockState": "abc", "WindowDimensions": { "Gain_W": 503 } },
		"Qt": { "snapToCues": true },
		"other": 1
	})");
	EXPECT_TRUE(upgradeRegistryKeys(r));
	EXPECT_EQ(r.exists("FOX"),CDataTree::ktNotExists);
	EXPECT_EQ(r.exists("Qt4"),CDataTree::ktNotExists);
	EXPECT_EQ(r.get<string>("Qt" DOT "mainWindowDockState",{}),"abc");
	EXPECT_EQ(r.get<int>("Qt" DOT "WindowDimensions" DOT "Gain_W",0),503);	// Qt4's, not FOX's
	EXPECT_TRUE(r.get<bool>("Qt" DOT "snapToCues",false));					// already under Qt, so kept
	EXPECT_EQ(r.get<vector<bool>>("Qt" DOT "showTimeUnits",{}),(vector<bool>{true,true,false}));
	EXPECT_EQ(r.get<int>("other",0),1);

	EXPECT_FALSE(upgradeRegistryKeys(r)); // nothing left to move
}

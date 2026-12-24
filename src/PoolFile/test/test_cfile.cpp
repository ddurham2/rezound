#include "gtest/gtest.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include <atomic>
#include <string>
#include <thread>
#include <vector>

#include "../CFile.h"

namespace {

// a fresh temporary directory per test, removed afterward
class CFileTest : public ::testing::Test
{
protected:
	std::string dir;

	void SetUp() override
	{
		char t[]="/tmp/rezound-cfile-XXXXXX";
		ASSERT_NE(mkdtemp(t),nullptr);
		dir=t;
	}
	void TearDown() override
	{
		const std::string cmd="rm -rf '"+dir+"'";
		ASSERT_EQ(system(cmd.c_str()),0);
	}

	std::string path(const char *name) const { return dir+"/"+name; }

	static off_t fileSize(const std::string &p)
	{
		struct stat st;
		return stat(p.c_str(),&st)==0 ? st.st_size : -1;
	}

	// writes a header the way CMultiFile did on a little-endian machine, followed by data
	static void writeLegacyFile(const std::string &p,uint64_t fileCount,const std::string &data)
	{
		unsigned char header[512]={0};
		memcpy(header,"CMFL",4);
		const uint32_t matchSignature=0x12345678;
		memcpy(header+4,&matchSignature,4);
		memcpy(header+8,&fileCount,8);
		const int fd=::open(p.c_str(),O_CREAT|O_TRUNC|O_WRONLY,0644);
		ASSERT_GE(fd,0);
		ASSERT_EQ(::write(fd,header,512),512);
		ASSERT_EQ(::write(fd,data.data(),data.size()),(ssize_t)data.size());
		::close(fd);
	}
};

TEST_F(CFileTest, new_file_gets_the_cmultifile_header)
{
	const std::string p=path("a");
	{
		CFile f;
		f.open(p,true);
		ASSERT_TRUE(f.isOpen());
		EXPECT_EQ(f.getSize(),0u);
		EXPECT_EQ(f.getActualSize(),512u);
		f.write("hello",5,0);
		EXPECT_EQ(f.getSize(),5u);
		f.close();
	}
	EXPECT_EQ(fileSize(p),512+5);

	unsigned char b[517];
	const int fd=::open(p.c_str(),O_RDONLY);
	ASSERT_EQ(::read(fd,b,sizeof(b)),(ssize_t)sizeof(b));
	::close(fd);
	EXPECT_EQ(memcmp(b,"CMFL",4),0);
	uint64_t fileCount;
	memcpy(&fileCount,b+8,8);
	EXPECT_EQ(fileCount,1u);
	for(int i=16;i<512;i++)
		ASSERT_EQ(b[i],0) << "header padding at " << i;
	EXPECT_EQ(memcmp(b+512,"hello",5),0);
}

TEST_F(CFileTest, opens_a_file_written_by_cmultifile_without_changing_its_header)
{
	const std::string p=path("legacy");
	writeLegacyFile(p,1,"some data");
	unsigned char before[512];
	{
		const int fd=::open(p.c_str(),O_RDONLY);
		ASSERT_EQ(::read(fd,before,512),512);
		::close(fd);
	}

	CFile f;
	f.open(p,false);
	EXPECT_EQ(f.getSize(),9u);
	char buf[10]={0};
	f.read(buf,9,0);
	EXPECT_STREQ(buf,"some data");
	f.close();

	unsigned char after[512];
	const int fd=::open(p.c_str(),O_RDONLY);
	ASSERT_EQ(::read(fd,after,512),512);
	::close(fd);
	EXPECT_EQ(memcmp(before,after,512),0);
}

TEST_F(CFileTest, refuses_a_file_cmultifile_split_into_several)
{
	const std::string p=path("split");
	writeLegacyFile(p,2,"part one");
	CFile f;
	EXPECT_THROW(f.open(p,false),std::exception);
	EXPECT_FALSE(f.isOpen());
}

TEST_F(CFileTest, missing_file_without_create_throws)
{
	CFile f;
	EXPECT_THROW(f.open(path("nope"),false),std::exception);
	EXPECT_FALSE(f.isOpen());
}

TEST_F(CFileTest, read_and_seek_bounds)
{
	CFile f;
	f.open(path("b"),true);
	f.write("0123456789",10,0);
	char buf[4];
	EXPECT_THROW(f.read(buf,4,8),std::exception);	// past the end
	EXPECT_THROW(f.read(buf,1,11),std::exception);
	CFile::RHandle h;
	EXPECT_THROW(f.seek(11,h),std::exception);

	// reads through a handle advance it
	f.seek(2,h);
	f.read(buf,3,h);
	EXPECT_EQ(std::string(buf,3),"234");
	EXPECT_EQ(f.tell(h),5u);
	f.read(buf,2,h);
	EXPECT_EQ(std::string(buf,2),"56");
}

TEST_F(CFileTest, set_size_grows_and_shrinks)
{
	const std::string p=path("c");
	CFile f;
	f.open(p,true);
	f.write("abcdef",6,0);
	f.setSize(3);
	EXPECT_EQ(f.getSize(),3u);
	EXPECT_EQ(fileSize(p),512+3);
	char buf[3];
	f.read(buf,3,0);
	EXPECT_EQ(std::string(buf,3),"abc");

	f.setSize(1000);
	EXPECT_EQ(f.getSize(),1000u);
	char z[997];
	f.read(z,997,3);
	for(char c:z)
		ASSERT_EQ(c,0);

	// the size survives reopening
	f.close();
	f.open(p,false);
	EXPECT_EQ(f.getSize(),1000u);
}

TEST_F(CFileTest, rename_keeps_contents)
{
	CFile f;
	f.open(path("old"),true);
	f.write("xyz",3,0);
	f.rename(path("new"));
	EXPECT_EQ(fileSize(path("old")),-1);
	char buf[3];
	f.read(buf,3,0);
	EXPECT_EQ(std::string(buf,3),"xyz");
	f.close(true); // removes it
	EXPECT_EQ(fileSize(path("new")),-1);
}

// CMultiFile split data at about 2GB; CFile must address well past 4GB in one file (stored sparse)
TEST_F(CFileTest, addresses_past_4GB)
{
	const std::string p=path("big");
	const CFile::l_addr_t far=(CFile::l_addr_t)5*1024*1024*1024+12345;
	CFile f;
	f.open(p,true);
	f.write("start",5,0);
	f.setSize(far);
	f.write("end",3,far);
	EXPECT_EQ(f.getSize(),far+3);
	f.close();

	EXPECT_EQ(fileSize(p),(off_t)(512+far+3));
	EXPECT_EQ(fileSize(p+".1"),-1); // no split files

	f.open(p,false);
	char buf[5];
	f.read(buf,3,far);
	EXPECT_EQ(std::string(buf,3),"end");
	f.read(buf,5,0);
	EXPECT_EQ(std::string(buf,5),"start");
}

// reads don't share a file position, so concurrent reads at different places don't interfere
TEST_F(CFileTest, concurrent_reads)
{
	CFile f;
	f.open(path("d"),true);
	const size_t N=1<<20;
	std::vector<uint32_t> data(N);
	for(size_t i=0;i<N;i++)
		data[i]=(uint32_t)(i*2654435761u);
	f.write(data.data(),N*sizeof(uint32_t),0);

	std::atomic<int> mismatches(0);
	std::vector<std::thread> threads;
	for(int t=0;t<4;t++)
		threads.emplace_back([&,t]{
			uint32_t buf[256];
			for(size_t i=t*1000;i+256<N;i+=4099)
			{
				f.read(buf,sizeof(buf),i*sizeof(uint32_t));
				if(memcmp(buf,&data[i],sizeof(buf))!=0)
					mismatches++;
			}
		});
	for(auto &th:threads)
		th.join();
	EXPECT_EQ(mismatches.load(),0);
}

} // namespace

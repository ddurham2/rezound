/* 
 * Copyright (C) 2002 - David W. Durham
 * 
 * This file is part of ReZound, an audio editing application, but
 * could be used for other applications which could use the PoolFile
 * class's functionality.
 * 
 * PoolFile is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 * 
 * PoolFile is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 * 
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#ifndef __CPoolFile_H__
#define __CPoolFile_H__

#include "../../config/common.h"

#include <stddef.h>
#include <stdint.h>

#include <atomic>
#include <map>
#include <mutex>
#include <queue>
#include <set>
#include <shared_mutex>
#include <string>
#include <vector>

#include "CFile.h"

template<class pool_element_t> class TStaticPoolAccesser;

// ??? perhaps rename the word 'pool' it's more of a line  that doesn't change order.. pool implies almost that the order doesnt matter

/*
 - This class maintains a file as blocks of large typed arrays called pools.

 - Logical addresses (l_addr_t) are positions within a pool; physical
   addresses (p_addr_t) are offsets in the file.  Both are 64-bit.

 - Use createPool to create pools giving it a name and the type of data being 
   stored in the pool.

 - Use getPoolAccesser to retrieve a pool accesser object to manipulate the
   size of and data within a pool.
*/
class CPoolFile
{
public:
	using l_addr_t = int64_t;		// a position within a pool (signed: users such as CSound use -1 for "no position")
	using p_addr_t = CFile::offset_t;	// an offset in the file; is written to file
	using alignment_t = uint32_t;	// is written to file
	using blocksize_t = uint32_t;	// is written to file
	using poolId_t = size_t;


	CPoolFile(const blocksize_t maxBlockSize=32768,const char *formatSignature="DavyBlox");
	CPoolFile(const CPoolFile &src)=delete;
	CPoolFile &operator=(const CPoolFile &src)=delete;
	virtual ~CPoolFile() noexcept;

	// open/close methods
	void openFile(const string _filename,const bool canCreate=true);

	// removes all files that would be generated if a pool file was opened with the given name
	// it cleans up the .SAT[12] files
	static void removeFile(const string filename);

	const bool isOpen() const;

	void copyToFile(const string filename);

	const string getFilename() const;
	void rename(const string newFilename);

	void flushData();

	// for now, since insertSpace doesn't backupSAT for speed reasons, I need 
	// to be able to call it in case of a crash after I'm finished inserting
	void backupSAT();

	void closeFile(const bool defrag,const bool removeFile);



	// mutex methods
	void sharedLock() const;
	const bool sharedTrylock() const;
	void sharedUnlock() const;
	const size_t getSharedLockCount() const;

	void exclusiveLock() const;
	const bool exclusiveTrylock() const;
	void exclusiveUnlock() const;
	const bool isExclusiveLocked() const;


	// accesser methods
	template<class pool_element_t> TStaticPoolAccesser<pool_element_t> getPoolAccesser(const poolId_t poolId);
	template<class pool_element_t> TStaticPoolAccesser<pool_element_t> getPoolAccesser(const string poolName);

	template<class pool_element_t> const TStaticPoolAccesser<pool_element_t> getPoolAccesser(const poolId_t poolId) const;
	template<class pool_element_t> const TStaticPoolAccesser<pool_element_t> getPoolAccesser(const string poolName) const;

	// these methods can be used to read raw data from a pool disregarding the alignment of the pool
	l_addr_t readPoolRaw(const poolId_t poolId,void *buffer,l_addr_t readSize,l_addr_t pos=0);
	l_addr_t readPoolRaw(const string poolName,void *buffer,l_addr_t readSize,l_addr_t pos=0);

	// these methods can be used to write raw data to a pool disregarding the alignment of the pool (the pool must already be the correct size before writing)
	l_addr_t writePoolRaw(const poolId_t poolId,const void *buffer,l_addr_t writeSize,l_addr_t pos=0);
	l_addr_t writePoolRaw(const string poolName,const void *buffer,l_addr_t writeSize,l_addr_t pos=0);


	// pool information/managment methods
	const l_addr_t getPoolSize(poolId_t poolId) const;
	const l_addr_t getPoolSize(const string poolName) const;

	template<class pool_element_t> TStaticPoolAccesser<pool_element_t> createPool(const string poolName,const bool throwOnExistance=true);

	void removePool(const poolId_t poolId);
	void removePool(const string poolName,const bool throwIfNotExists=true);
	void clear(); // removes all pools

	const bool containsPool(const string poolName) const;

	// ??? these may not be ncessary to have as public.. then remove the one that takes a string
	const alignment_t getPoolAlignment(const poolId_t poolId) const;
	const alignment_t getPoolAlignment(const string poolName) const;

	// these can be used to change the alignment of a pool, but the pool MUST be empty when this operation is performed
	void setPoolAlignment(const poolId_t poolId,size_t alignment);
	void setPoolAlignment(const string poolName,size_t alignment);

	void swapPools(const poolId_t poolId1,const poolId_t poolId2);
	void swapPools(const string poolName1,const string poolName2);

	const size_t getPoolIndexCount() const; // to iterate through the pools use this method and getPoolIdByIndex(); the indexes will access the pools in alphabetical order

	const poolId_t getPoolIdByName(const string poolName) const;
	const poolId_t getPoolIdByIndex(const size_t index) const; // where index is 0 to getPoolIndexCount()-1
	const string getPoolNameById(const poolId_t poolId) const;
	const bool isValidPoolId(const poolId_t poolId) const;

	void clearPool(const poolId_t poolId);
	void clearPool(const string poolName);

	const p_addr_t getFileSize() const;


	// methods to make sure that the pool file is consistant
	void verifyAllBlockInfo(bool expectContinuousPhysicalAllocs=false);
	void printSAT() const;
	
	// returns whether it did anything
	bool defrag();

#ifndef TESTING_TPOOLFILE
private:
#endif

	struct RLogicalBlock;

	template <class T> friend class TPoolAccesser;
	template <class T> friend class TStaticPoolAccesser;

	friend struct RLogicalBlock;

	mutable std::shared_timed_mutex structureMutex; // only need std::shared_mutex, but that's c++17
	mutable std::atomic<size_t> m_sharedLockCount{0};
	mutable std::atomic<bool> m_isExclusiveLocked{false};

	mutable std::mutex accesserInfoMutex;

	const char *formatSignature;

	static constexpr p_addr_t leadingDataSize=512; // the file's header, before the blocks

	const blocksize_t maxBlockSize;
	const l_addr_t maxLogicalAddress;
	const p_addr_t maxPhysicalAddress;

	bool opened;
	string filename,SATFilename;

	CFile blockFile;

	struct RPoolInfo
	{
		l_addr_t size;
		alignment_t alignment;
		bool isValid; // false if the pool has been removed, but the poolId hasn't been reused yet

		RPoolInfo();
		RPoolInfo(const l_addr_t _size,const alignment_t _alignment,const bool _isValid);
		RPoolInfo(const RPoolInfo &src);
		RPoolInfo &operator=(const RPoolInfo &src);

		void writeToFile(CFile *f,CFile::RHandle &fileHandle) const;
		void readFromFile(CFile *f,CFile::RHandle &fileHandle,int formatVersion);
	};

	map<const string,poolId_t> poolNames;	// the integer data indexes into pools and SAT given a name string key, which is the 'poolId'
	vector<RPoolInfo> pools;		// this list is parallel to SAT
	vector<vector<RLogicalBlock> > SAT;	// the outer vector is parallel to pools; note, the inner vector is kept sorted by logicalStart, so we shan't modify logicalStart such that it becomes out of order


	// Misc
	void setup();
	void init(const bool createInitialCachedBlocks=true);
	const bool prvGetPoolIdByName(const string poolName,poolId_t &poolId) const;
	const p_addr_t getProceedingPoolSizes(const poolId_t poolId) const;
	const blocksize_t getMaxBlockSizeFromAlignment(const alignment_t alignment) const;
	void writeMetaData(CFile *f,bool writeSAT);
	void prvCreatePool(const string poolName,const alignment_t alignment,const bool throwOnExistance=true,const bool useOldPoolIds=true);
	void addPool(const poolId_t poolId,const alignment_t alignment,bool isValid);
	const string getPoolDescription(const poolId_t poolId) const;
	void writeDirtyIndicator(const bool dirty,CFile *f);
	void appendNewSAT();

	void offsetLogicalAddressSpace(vector<RLogicalBlock>::iterator first,vector<RLogicalBlock>::iterator end,const l_addr_t offset,int add_or_sub);

	// Structural Integrity Methods
	CFile SATFiles[2]; // for now, I just use the same IO module for storing the SATs as well as the data... when 64bit FS is normal.. there won't be a difference
	uint8_t whichSATFile;
	void openSATFiles(const bool mustExist=false);
	void closeSATFiles(const bool removeFiles=true);
	void writeWhichSATFile();
	void writeSATToFile(CFile *f,const p_addr_t writeWhere);
	void restoreSAT(int formatVersion);
	void buildSATFromFile(CFile *f,const p_addr_t readWhere,int formatVersion);

	// SAT operations
	const size_t findSATBlockContaining(const poolId_t poolId,const l_addr_t where,bool &atStartOfBlock) const;

	static const bool isInWindow(const p_addr_t start,const p_addr_t end,const p_addr_t windowStart,const p_addr_t windowEnd);
	void joinAllAdjacentBlocks();
	void joinAdjacentBlocks(const poolId_t poolId);
	void joinAdjacentBlocks(const poolId_t poolId,const size_t firstBlockIndex,const size_t blockCount);

	// Pool modification
	void insertSpace(const poolId_t poolId,const l_addr_t peWhere,const l_addr_t peCount);
	void removeSpace(const poolId_t poolId,const l_addr_t peWhere,const l_addr_t peCount);
		// moves peCount pool-elements of data from the srcPoolId at peSrcWhere to the destPoolId at peDestWhere
	void moveData(const poolId_t destPoolId,const l_addr_t peDestWhere,const poolId_t srcPoolId,const l_addr_t peSrcWhere,const l_addr_t peCount);

	// Pool Data Access
	struct RCachedBlock
	{
		poolId_t poolId;
		void *buffer;
		size_t referenceCount;
		bool dirty;
		l_addr_t logicalStart;
		blocksize_t size;

		RCachedBlock(const blocksize_t maxBlockSize);
		virtual ~RCachedBlock() noexcept;
		bool containsAddress(l_addr_t where) const;
		void init(const poolId_t _poolId,const l_addr_t _logicalStart,const blocksize_t _size);
	};

	// 'char', just to have something since the list needs to hold pointers to all types of TStaticAccesser instantiation
	using CGenericPoolAccesser = TStaticPoolAccesser<char>;
	vector<const CGenericPoolAccesser *> accessers;

	deque<RCachedBlock *> unusedCachedBlocks;	// available, not caching anything
	set<RCachedBlock *> unreferencedCachedBlocks;	// is caching data, but is not currently referenced by any PoolAccesser object
	set<RCachedBlock *> activeCachedBlocks;		// is caching data, and is currently being used by one or more PoolAccesser objects


	template<class pool_element_t> void cacheBlock(const l_addr_t byteWhere,const TStaticPoolAccesser<pool_element_t> *accesser);
	template<class pool_element_t> void invalidateAccesser(const TStaticPoolAccesser<pool_element_t> *accesser);
	void invalidateCachedBlock(RCachedBlock *cachedBlock);
	template<class pool_element_t> void unreferenceCachedBlock(const TStaticPoolAccesser<pool_element_t> *accesser);
	void invalidateAllCachedBlocks(bool allPools=true,poolId_t poolId=0);
	template<class pool_element_t> void addAccesser(const TStaticPoolAccesser<pool_element_t> *accesser);
	template<class pool_element_t> void removeAccesser(const TStaticPoolAccesser<pool_element_t> *accesser);

	bool physicallyMoveBlock(RLogicalBlock &block,p_addr_t physicallyWhere,map<p_addr_t,p_addr_t> &physicalBlockList,int8_t *temp);

	struct RLogicalBlock
	{
		l_addr_t logicalStart;	// key
		blocksize_t size;	// data 
		p_addr_t physicalStart;	// data

		RLogicalBlock();
		RLogicalBlock(const l_addr_t _logicalStart);
		RLogicalBlock(const RLogicalBlock &src);
		RLogicalBlock &operator=(const RLogicalBlock &src);

		const bool operator==(const RLogicalBlock &src) const;
		const bool operator!=(const RLogicalBlock &src) const { return !operator==(src); }
		const bool operator>(const RLogicalBlock &src) const { return !operator<=(src); }
		const bool operator>=(const RLogicalBlock &src) const { return !operator<(src); }
		const bool operator<(const RLogicalBlock &src) const;
		const bool operator<=(const RLogicalBlock &src) const { return operator<(src) || operator==(src); }

		const size_t getMemSize(int formatVersion);
		void writeToMem(uint8_t *mem,size_t &offset) const;
		void readFromMem(const uint8_t *mem,size_t &offset,int formatVersion);

		void print() const;
	};


	class CPhysicalAddressSpaceManager
	{
	public:
		CPhysicalAddressSpaceManager(CFile &file);

			// returns the addr of the new physical block
		p_addr_t alloc(blocksize_t size);
			// returns the addr of the new (right side) physical block created by the split
		p_addr_t split_block(p_addr_t addr,blocksize_t newBlockStartsAt);
			// returns the new addr of the physical block
		p_addr_t partial_free(p_addr_t addr,p_addr_t newAddr,blocksize_t newSize);
		void free(p_addr_t addr);
		void free_all();

			// allocate space by appending space to the file
		p_addr_t appendAlloc(const p_addr_t size);


			// if addr1 is followed immediately by addr2 then this method will join the blocks
			// together, making only addr1 an allocated block of a now larger size
		void join_blocks(p_addr_t addr1,p_addr_t addr2);

		void buildFromSAT(const vector<vector<RLogicalBlock> > &SAT);

		void make_file_smallest();


		void verify(bool expectContinuousPhysicalAllocs=false);
		void print() const;

		// only used by verifyAllBlockInfo
		bool isAlloced(p_addr_t addr) const { return alloced.find(addr)!=alloced.end(); }
		blocksize_t getAllocedSize(p_addr_t addr) const { return isAlloced(addr) ? (alloced.find(addr)->second) : 0; }

		// just a utility function for verification
		static bool overlap(p_addr_t addr1,p_addr_t size1,p_addr_t addr2,p_addr_t size2);


			// ??? these should be private, they're only called by CPoolFile::physicallyMoveBlock, but I can't figure out the friend syntax
		void set_file_size(const p_addr_t newSize);
		const p_addr_t get_file_size() const;

#ifndef TESTING_TPOOLFILE
	private:
#endif

		CFile &file;

		// physical address space: [...XXXX...X....XXXXX...XX...XXXX....X...]
		//      X's are allocated .'s are holes
		//
		// alloced is indexed by the start of the allocated block, the key, and its data is the size of the block
		// holes is indexed by the start of an unalloced block, the key, and its data is the size of the unallocated block
		// holeSizeIndex is indexed by the size a hole, the key, and its data is an iterator into holes for that unallocated block
	
		//          start,    size
		using alloced_t = map<p_addr_t, blocksize_t>;
		alloced_t alloced;

		//          start,    size
		using holes_t = map<p_addr_t, p_addr_t>;
		holes_t holes;

		//               size,    iterator into holes
		using holeSizeIndex_t = multimap<p_addr_t,holes_t::iterator>;
		holeSizeIndex_t holeSizeIndex;

		holeSizeIndex_t::iterator findHoleSizeIndexEntry(const p_addr_t size,const p_addr_t addr);

		// used for optimizing repeated consecutive appends
		// 	know these two things tells us if there will be no hole to fit a new alloc into
		p_addr_t lastAllocSize;
		bool lastAllocAppended;
		
	} pasm;


	// inserts i, into container, c, in its sorted location
	template<class C,class I> static void sortedInsert(C &c,const I &i);

	// read/write a string to a CFile
	static void readString(string &s,CFile *f,CFile::RHandle &fileHandle);
	static void writeString(const string &s,CFile *f,CFile::RHandle &fileHandle);

};


// --- member templates (on the pool's element type) ---

#include <stdexcept>
#include <istring>

#include "TStaticPoolAccesser.h"

template<class pool_element_t> TStaticPoolAccesser<pool_element_t> CPoolFile::getPoolAccesser(const poolId_t poolId)
{
	if(!opened)
		throw runtime_error(string(__func__)+" -- no file is open");
	if(!isValidPoolId(poolId))
		throw runtime_error(string(__func__)+" -- invalid poolId parameter: "+istring(poolId));
	if(sizeof(pool_element_t)!=pools[poolId].alignment)
		throw runtime_error(string(__func__)+" -- method instantiated with a type whose size does not match the pool's alignment: sizeof(pool_element_t): "+istring(sizeof(pool_element_t))+" -- "+getPoolDescription(poolId));

	TStaticPoolAccesser<pool_element_t> accesser(this,poolId);
	return accesser;
}

template<class pool_element_t> TStaticPoolAccesser<pool_element_t> CPoolFile::getPoolAccesser(const string poolName)
{
	return getPoolAccesser<pool_element_t>(getPoolIdByName(poolName));
}

template<class pool_element_t> const TStaticPoolAccesser<pool_element_t> CPoolFile::getPoolAccesser(const poolId_t poolId) const
{
	if(!opened)
		throw runtime_error(string(__func__)+" -- no file is open");
	if(!isValidPoolId(poolId))
		throw runtime_error(string(__func__)+" -- invalid poolId parameter: "+istring(poolId));
	if(sizeof(pool_element_t)!=pools[poolId].alignment)
		throw runtime_error(string(__func__)+" -- method instantiated with a type whose size does not match the pool's alignment: sizeof(pool_element_t): "+istring(sizeof(pool_element_t))+" -- "+getPoolDescription(poolId));

	const TStaticPoolAccesser<pool_element_t> accesser(const_cast<CPoolFile *>(this),poolId);
	return accesser;
}

template<class pool_element_t> const TStaticPoolAccesser<pool_element_t> CPoolFile::getPoolAccesser(const string poolName) const
{
	return getPoolAccesser<pool_element_t>(getPoolIdByName(poolName));
}

template<class pool_element_t> TStaticPoolAccesser<pool_element_t> CPoolFile::createPool(const string poolName,const bool throwOnExistance)
{
	if(!opened)
		throw runtime_error(string(__func__)+" -- no file is open");
	prvCreatePool(poolName,sizeof(pool_element_t),throwOnExistance);

	return getPoolAccesser<pool_element_t>(poolName);
}

template<class pool_element_t> void CPoolFile::cacheBlock(const l_addr_t peWhere,const TStaticPoolAccesser<pool_element_t> *accesser)
{
	std::unique_lock<std::mutex> lock(accesserInfoMutex);

		// assume is valid
	const poolId_t poolId=accesser->poolId;

	if(peWhere>=maxLogicalAddress/(l_addr_t)sizeof(pool_element_t))
		throw runtime_error(string(__func__)+" -- invalid peWhere "+istring(peWhere)+" for pool ("+getPoolDescription(poolId)+")");

	const l_addr_t byteWhere=peWhere*sizeof(pool_element_t);

	unreferenceCachedBlock(accesser);

	RCachedBlock *found=nullptr;

	// look to see if this block is already cached in the active cached blocks
	for(auto i=activeCachedBlocks.begin();i!=activeCachedBlocks.end();i++)
	{
		RCachedBlock *cachedBlock=(*i);
		if(cachedBlock->poolId==poolId && cachedBlock->containsAddress(byteWhere))
		{
			found=cachedBlock;
			break;
		}
	}

	// if not found then look to see if this block is already cached in the unreferenced cached blocks
	if(found==nullptr)
	{
		for(auto i=unreferencedCachedBlocks.begin();i!=unreferencedCachedBlocks.end();i++)
		{
			RCachedBlock *cachedBlock=(*i);
			if(cachedBlock->poolId==poolId && cachedBlock->containsAddress(byteWhere))
			{
				found=cachedBlock;
				unreferencedCachedBlocks.erase(i);
				break;
			}
		}

		if(found==nullptr)
		{	// use an unused block if available or take the LRUed unreferenced cached block if available or finally create a new one

			// validate address
			if(byteWhere>=getPoolSize(poolId))
			{
				accesser->init();
				throw runtime_error(string(__func__)+" -- invalid peWhere "+istring(peWhere)+" for pool ("+getPoolDescription(poolId)+")");
			}

			bool dummy;
			const size_t SATIndex=findSATBlockContaining(poolId,byteWhere,dummy);

			// use an unused one if available
			if(!unusedCachedBlocks.empty())
			{
				found=unusedCachedBlocks.front();
				unusedCachedBlocks.pop_front();
			}

			if(found==nullptr)
			{	// invalidate an unreferenced one or create a new one if none are available
				if(!unreferencedCachedBlocks.empty())
				{	// create an unused one from the unreferencedCachedBlocks
					invalidateCachedBlock(*unreferencedCachedBlocks.begin());
					// ??? sanity check
					if(unusedCachedBlocks.empty())
					{
						printf("what? one's supposed to be there now...\n");
						exit(0);
					}
					found=unusedCachedBlocks.front();
					unusedCachedBlocks.pop_front();
				}
				else
					found=new RCachedBlock(maxBlockSize);
			}

			// could check of found==NULL here... error if so

			blockFile.read(found->buffer,SAT[poolId][SATIndex].size,SAT[poolId][SATIndex].physicalStart+leadingDataSize);

			// initialize the cachedBlock
			found->init(poolId,SAT[poolId][SATIndex].logicalStart,SAT[poolId][SATIndex].size);
		}
		activeCachedBlocks.insert(found);
	}

	found->referenceCount++;
	accesser->startAddress=(found->logicalStart)/sizeof(pool_element_t);
	accesser->endAddress=((found->logicalStart+found->size)/sizeof(pool_element_t))-1;
	accesser->cacheBuffer=(pool_element_t *)(found->buffer);
	accesser->dirty=false;
	accesser->cachedBlock=found;
}

template<class pool_element_t> void CPoolFile::invalidateAccesser(const TStaticPoolAccesser<pool_element_t> *accesser)
{
	RCachedBlock *cachedBlock=accesser->cachedBlock;
	if(cachedBlock!=nullptr)
		unreferenceCachedBlock(accesser);
}

template<class pool_element_t> void CPoolFile::unreferenceCachedBlock(const TStaticPoolAccesser<pool_element_t> *accesser)
{
	RCachedBlock *cachedBlock=accesser->cachedBlock;
	if(cachedBlock!=nullptr)
	{
		cachedBlock->dirty |= accesser->dirty;
		cachedBlock->referenceCount--;
		if(cachedBlock->referenceCount==0)
		{	// move cachedBlock from activeQueue to unreferencedQueue
			auto i=activeCachedBlocks.find(cachedBlock);
			if(i!=activeCachedBlocks.end())
				activeCachedBlocks.erase(i);
			unreferencedCachedBlocks.insert(cachedBlock);
		}
		accesser->init();
	}
}

template<class pool_element_t> void CPoolFile::addAccesser(const TStaticPoolAccesser<pool_element_t> *accesser)
{
	std::unique_lock<std::mutex> lock(accesserInfoMutex);
	accessers.push_back((const CGenericPoolAccesser *)accesser);
		// ??? I used to make sure that it wasn't already there
}

template<class pool_element_t> void CPoolFile::removeAccesser(const TStaticPoolAccesser<pool_element_t> *accesser)
{
	std::unique_lock<std::mutex> lock(accesserInfoMutex);
	invalidateAccesser(accesser);

	//						??? see about changing this to lower_bound... figure out just if lower_bound-1 or upper_bound-1 should be used
	auto i=find(accessers.begin(),accessers.end(),(const CGenericPoolAccesser *)accesser);
	if(i!=accessers.end())
		accessers.erase(i);
}

template<class C,class I> void CPoolFile::sortedInsert(C &c,const I &i)
{
		// ??? need an overloaded version which doesn't always start from the beginning
	c.insert(lower_bound(c.begin(),c.end(),i),i);
}

#endif

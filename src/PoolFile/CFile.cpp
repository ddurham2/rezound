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

#include "CFile.h"

#include <string.h>
#include <errno.h>
#include <stdio.h> // for rename
#include <stdlib.h> // for rand

#include <limits>
#include <stdexcept>

#include <istring>

#include <CPath.h>
#include <endian_util.h>

#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

/*
 * The 512 byte header at the start of the file (the format written by the former CMultiFile):
 *	offset 0: uint32_t signature		"CMFL"; always stored little-endian; +1 if the header was written on a big-endian machine
 *	offset 4: uint32_t matchSignature	random number identifying the file
 *	offset 8: uint64_t fileCount		how many files the data was split into; always 1 when written by CFile
 *	then zeros up to 512 bytes
 * matchSignature and fileCount are stored in the byte order of the machine that wrote them.
 */
static_assert(sizeof(off_t)>=8,"CFile needs a 64-bit off_t for files over 2GB (build with -D_FILE_OFFSET_BITS=64)");

#define HEADER_SIZE 512
#define SIGNATURE_OFFSET 0
#define MATCH_SIGNATURE_OFFSET 4
#define FILE_COUNT_OFFSET 8

static uint32_t headerSignature()
{
	uint32_t s;
	memcpy(&s,"CMFL",sizeof(s)); // in host byte order, as CMultiFile defined it
	return s;
}

static const string errnoString(int errNO)
{
	return strerror(errNO);
}

CFile::CFile() :
	fd(-1),
	matchSignature(0),
	size(0)
{
}

CFile::~CFile()
{
	close(false);
}

void CFile::open(const string _filename,const bool canCreate)
{
	if(isOpen())
		throw runtime_error(string(__func__)+" -- already opened");

	if(canCreate)
		CPath(_filename).touch();

	// ??? we need some way of not allowing other processes to open this file once it's open here
	fd=::open(_filename.c_str(),O_RDWR);
	if(fd<0)
	{
		const int errNO=errno;
		throw runtime_error(string(__func__)+" -- expected file not found: "+_filename+" -- "+errnoString(errNO));
	}
	filename=_filename;

	try
	{
		readHeader();
		writeHeader();

		size=getActualSize()-HEADER_SIZE;
	}
	catch(...)
	{
		close(false);
		throw;
	}
}

void CFile::close(bool removeFile)
{
	if(isOpen())
	{
		::close(fd);
		fd=-1;

		if(removeFile)
			unlink(filename.c_str());
	}
	filename="";
	size=0;
}

void CFile::rename(const string newFilename)
{
	const string origFilename=filename;
	close(false);

	if(::rename(origFilename.c_str(),newFilename.c_str())!=0)
	{
		const int errNO=errno;
		open(origFilename,false);
		throw runtime_error(string(__func__)+" -- error renaming "+origFilename+" to "+newFilename+" -- "+errnoString(errNO));
	}

	open(newFilename,false);
}

void CFile::seek(const l_addr_t position,RHandle &handle) const
{
	if(position>size)
		throw runtime_error(string(__func__)+" -- attempting to seek beyond the end of the file size: "+istring(position));
	handle.position=position;
}

const CFile::l_addr_t CFile::tell(RHandle &handle) const
{
	return handle.position;
}

void CFile::read(void *buffer,const l_addr_t count,RHandle &handle) const
{
	if(!isOpen())
		throw runtime_error(string(__func__)+" -- not opened");
	if(handle.position>size || (size-handle.position)<count)
		throw runtime_error(string(__func__)+" -- attempting to read beyond the end of the file size; position: "+istring(handle.position)+" count: "+istring(count));

	l_addr_t done=0;
	while(done<count)
	{
		const ssize_t lengthRead=::pread(fd,(uint8_t *)buffer+done,count-done,(off_t)(HEADER_SIZE+handle.position+done));
		if(lengthRead<0)
		{
			const int errNO=errno;
			if(errNO==EINTR)
				continue;
			throw runtime_error(string(__func__)+" -- error reading from file: "+filename+" -- where: "+istring(handle.position+done)+"+"+istring(HEADER_SIZE)+" count: "+istring(count-done)+" strerror: "+errnoString(errNO));
		}
		else if(lengthRead==0)
			throw runtime_error(string(__func__)+" -- unexpected end of file reading from file: "+filename+" -- where: "+istring(handle.position+done)+"+"+istring(HEADER_SIZE)+" count: "+istring(count-done));
		done+=lengthRead;
	}
	handle.position+=count;
}

void CFile::read(void *buffer,const l_addr_t count,const l_addr_t position) const
{
	RHandle handle;
	seek(position,handle);
	read(buffer,count,handle);
}

void CFile::write(const void *buffer,const l_addr_t count,RHandle &handle)
{
	if(!isOpen())
		throw runtime_error(string(__func__)+" -- not opened");
	if(handle.position+count>(l_addr_t)numeric_limits<off_t>::max()-HEADER_SIZE)
		throw runtime_error(string(__func__)+" -- insufficient space to write "+istring(count)+" more bytes");

	l_addr_t done=0;
	while(done<count)
	{
		// writing past the end of the file grows it
		const ssize_t lengthWritten=::pwrite(fd,(const uint8_t *)buffer+done,count-done,(off_t)(HEADER_SIZE+handle.position+done));
		if(lengthWritten<0)
		{
			const int errNO=errno;
			if(errNO==EINTR)
				continue;
			throw runtime_error(string(__func__)+" -- error writing to file: "+filename+" -- where: "+istring(handle.position+done)+"+"+istring(HEADER_SIZE)+" count: "+istring(count-done)+" strerror: "+errnoString(errNO));
		}
		else if(lengthWritten==0)
			throw runtime_error(string(__func__)+" -- error writing to file: "+filename+" -- where: "+istring(handle.position+done)+"+"+istring(HEADER_SIZE)+" count: "+istring(count-done)+" -- perhaps the disk is full");
		done+=lengthWritten;
	}
	handle.position+=count;
	if(handle.position>size)
		size=handle.position;
}

void CFile::write(const void *buffer,const l_addr_t count,const l_addr_t position)
{
	RHandle handle;
	seek(position,handle);
	write(buffer,count,handle);
}

void CFile::setSize(const l_addr_t newSize)
{
	if(!isOpen())
		throw runtime_error(string(__func__)+" -- not opened");
	if(newSize>(l_addr_t)numeric_limits<off_t>::max()-HEADER_SIZE)
		throw runtime_error(string(__func__)+" -- insufficient space to grow data size to: "+istring(newSize));

	setFileSize((off_t)(newSize+HEADER_SIZE));
	size=newSize;
}

void CFile::sync() const
{
	// intentionally a no-op, as it was in CMultiFile
	//fsync(fd);
}

const CFile::l_addr_t CFile::getActualSize() const
{
	if(!isOpen())
		throw runtime_error(string(__func__)+" -- not opened");

	struct stat statBuf;
	if(fstat(fd,&statBuf)!=0)
	{
		const int errNO=errno;
		throw runtime_error(string(__func__)+" -- error getting the size of file: "+filename+" -- "+errnoString(errNO));
	}
	return statBuf.st_size;
}

const CFile::l_addr_t CFile::getSize() const
{
	if(!isOpen())
		throw runtime_error(string(__func__)+" -- not opened");
	return size;
}

void CFile::readHeader()
{
	uint8_t header[HEADER_SIZE];
	const ssize_t lengthRead=::pread(fd,header,HEADER_SIZE,0);

	uint32_t signature=0;
	uint32_t _matchSignature=0;
	uint64_t fileCount=0;
	if(lengthRead==HEADER_SIZE)
	{
		memcpy(&signature,header+SIGNATURE_OFFSET,sizeof(signature));
		memcpy(&_matchSignature,header+MATCH_SIGNATURE_OFFSET,sizeof(_matchSignature));
		memcpy(&fileCount,header+FILE_COUNT_OFFSET,sizeof(fileCount));
		lethe(&signature); // the signature is always stored little-endian
	}

	if(lengthRead==HEADER_SIZE && (signature==headerSignature() || signature==headerSignature()+1))
	{
		// the signature is +1 if the header was written on a big-endian machine
		const bool writtenBigEndian=(signature==headerSignature()+1);
#ifdef WORDS_BIGENDIAN
		if(!writtenBigEndian)
		{
			lethe(&_matchSignature);
			lethe(&fileCount);
		}
#else
		if(writtenBigEndian)
		{
			bethe(&_matchSignature);
			bethe(&fileCount);
		}
#endif

		if(fileCount!=1)
			throw runtime_error(string(__func__)+" -- "+filename+" was split into "+istring(fileCount)+" files (\""+filename+"\", \""+filename+".1\", ...) by an older version, which is not supported");

		matchSignature=_matchSignature;
	}
	else
	{ // a new file (or one without a header): make up a new match signature
		matchSignature=0;
		for(int t=0;t<4;t++)
			matchSignature=(matchSignature<<8)|(uint32_t)(rand()%256);
	}
}

void CFile::writeHeader()
{
	uint32_t signature=headerSignature();
#ifdef WORDS_BIGENDIAN
	signature++;
#endif
	hetle(&signature); // the signature is always stored little-endian
	const uint64_t fileCount=1;

	uint8_t header[HEADER_SIZE]={0};
	memcpy(header+SIGNATURE_OFFSET,&signature,sizeof(signature));
	memcpy(header+MATCH_SIGNATURE_OFFSET,&matchSignature,sizeof(matchSignature));
	memcpy(header+FILE_COUNT_OFFSET,&fileCount,sizeof(fileCount));

	const ssize_t wroteLength=::pwrite(fd,header,HEADER_SIZE,0);
	if(wroteLength<0)
	{
		const int errNO=errno;
		throw runtime_error(string(__func__)+" -- error writing header to file: "+filename+" -- strerror: "+errnoString(errNO));
	}
	else if(wroteLength!=HEADER_SIZE)
		throw runtime_error(string(__func__)+" -- error writing header to file: "+filename+" -- wroteLength/HEADER_SIZE: "+istring(wroteLength)+"/"+istring(HEADER_SIZE));
}

void CFile::setFileSize(const off_t newFileSize)
{
	if(ftruncate(fd,newFileSize))
	{
		const int err=errno;
		if(err==EPERM)
		{ // "Operation not Permitted" (most likely this is an fat partition, or one that doesn't support sparse files)

			// In linux, the FAT file system does not support making the file bigger with ftruncate
			// I started a thread in the linux-fsdevel mailing list, but evenutually received thsi reply
			//
			//     Exactly. We could extended file for you, but we decided that instead of
			//     writting zeroes to disk for next couple of hours during one ftruncate()
			//     call we leave decision on you - if you really want to extend file, use
			//     something else (loop in write and paint some progress bar for impatient
			//     user). You can lookup discussion why Al Viro (if my memory serves
			//     correctly) decided to not support extending files on filesystems
			//     which do not support holes - linux-fsdevel archive should contain it
			//     (I think that ~18 months ago, but I'm not sure at all).
			//                                         Best regards,
			//                                            Petr Vandrovec
			//                                            vandrove@vc.cvut.cz

			const auto currentFileSize=(off_t)getActualSize();
			if(currentFileSize<=newFileSize)
			{ // write zeros to the end of the file
				const char buffer[1024]={0};
				off_t pos=currentFileSize;
				while(pos<newFileSize)
				{
					const size_t len=(size_t)min<off_t>(sizeof(buffer),newFileSize-pos);
					const ssize_t wrote=::pwrite(fd,buffer,len,pos);
					if(wrote<0 && errno==EINTR)
						continue;
					if(wrote<=0)
					{
						printf("error changing block file size: %s\n",strerror(errno));
						exit(1);
					}
					pos+=wrote;
				}
				return;
			}
		}

		// ??? may want to seriously consider making this an exception, but if I
		// do I need know know all the conditions underwhich it could happen and
		// undo whever might assume that the operation was going to succeed
		printf("error changing block file size: %s\n",strerror(err));
		exit(1);
	}
}

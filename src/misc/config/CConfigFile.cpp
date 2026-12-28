/*
 * Copyright (C) 2026 - David W. Durham
 *
 * This file is part of ReZound, an audio editing application.
 *
 * ReZound is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation; either version 2 of the License,
 * or (at your option) any later version.
 *
 * ReZound is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA
 */

#include "CConfigFile.h"

#include <cerrno>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>

#include <fcntl.h>
#include <unistd.h>

std::function<void(const string &)> CConfigFile::saveErrorHandler;

namespace
{
	const string errorText(const string &what,const string &filename)
	{
		return what+" "+filename+": "+strerror(errno);
	}
}


CConfigFile::CConfigFile(const string &_filename) :
	filename(_filename)
{
	tree.setSourceName(filename);

	if(::access(filename.c_str(),F_OK)!=0 && errno==ENOENT)
		return; // a new file

	std::ifstream in(filename,std::ios::binary);
	if(!in)
		throw runtime_error(errorText("error opening",filename));
	std::ostringstream text;
	text<<in.rdbuf();
	if(in.bad())
		throw runtime_error("error reading "+filename);
	if(text.str().find_first_not_of(" \t\r\n")!=string::npos)
		tree.fromJSON(text.str());
}

CConfigFile::CConfigFile()
{
}

CConfigFile::~CConfigFile()
{
}

void CConfigFile::setSaveErrorHandler(std::function<void(const string &message)> handler)
{
	saveErrorHandler=std::move(handler);
}

void CConfigFile::save() const
{
	if(filename.empty())
		return;

	const string text=tree.toJSON()+"\n";

	// write it all to a new file first; if that fails (e.g. the disk is full), the old file is untouched
	const string tempFilename=filename+".tmp";
	const int fd=::open(tempFilename.c_str(),O_WRONLY|O_CREAT|O_TRUNC|O_CLOEXEC,0644);
	if(fd<0)
		throw runtime_error(errorText("error creating",tempFilename));

	const auto fail=[&](const string &what)
	{
		const string msg=errorText(what,tempFilename);
		::close(fd);
		::unlink(tempFilename.c_str());
		throw runtime_error(msg);
	};

	size_t written=0;
	while(written<text.size())
	{
		const ssize_t n=::write(fd,text.data()+written,text.size()-written);
		if(n<0)
		{
			if(errno==EINTR)
				continue;
			fail("error writing");
		}
		written+=(size_t)n;
	}
	if(::fsync(fd)!=0)
		fail("error flushing");
	if(::close(fd)!=0)
	{
		const string msg=errorText("error closing",tempFilename);
		::unlink(tempFilename.c_str());
		throw runtime_error(msg);
	}

	// replacing the old file with the new one is a single step
	if(::rename(tempFilename.c_str(),filename.c_str())!=0)
	{
		const string msg=errorText("error renaming "+tempFilename+" to",filename);
		::unlink(tempFilename.c_str());
		throw runtime_error(msg);
	}

	// make the rename itself survive a crash
	const size_t slash=filename.rfind('/');
	const string dir=slash==string::npos ? string(".") : (slash==0 ? string("/") : filename.substr(0,slash));
	const int dirfd=::open(dir.c_str(),O_RDONLY|O_DIRECTORY|O_CLOEXEC);
	if(dirfd>=0)
	{
		::fsync(dirfd);
		::close(dirfd);
	}
}



CConfigFile::Writer::Writer(CConfigFile *_file) :
	file(_file),
	before(new CDataTree(_file->tree)),
	saved(false)
{
}

CConfigFile::Writer::Writer(Writer &&src) :
	file(src.file),
	before(std::move(src.before)),
	saved(src.saved)
{
	src.saved=true;
}

CConfigFile::Writer::~Writer()
{
	if(saved)
		return;
	try
	{
		file->save();
	}
	catch(const exception &e)
	{
		if(saveErrorHandler)
			saveErrorHandler(e.what());
		else
			cerr << e.what() << endl;
	}
}

void CConfigFile::Writer::commit()
{
	file->save();
	saved=true;
	before.reset(new CDataTree(file->tree));
}

void CConfigFile::Writer::ignore()
{
	if(before)
		file->tree=*before;
	saved=true;
}

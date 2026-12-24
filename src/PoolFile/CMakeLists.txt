cmake_minimum_required(VERSION 3.1)	
project(misc)

add_library(PoolFile STATIC
	CFile.cpp
	CFile.h
	#TPoolAccesser.cpp
	TPoolAccesser.h
	#TPoolFile.cpp
	TPoolFile.h
	#TStaticPoolAccesser.cpp
	TStaticPoolAccesser.h
)


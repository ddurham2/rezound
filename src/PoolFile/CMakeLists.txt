cmake_minimum_required(VERSION 3.16)
project(misc)

add_library(PoolFile STATIC
	CFile.cpp
	CFile.h
	CPoolFile.cpp
	CPoolFile.h
	TPoolAccesser.h
	TStaticPoolAccesser.h
)


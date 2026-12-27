/*
 * Writes the fixtures in this directory the way ReZound did before it used
 * FFmpeg, to check that such files still load:
 *   old_libaudiofile.wav: saved through libaudiofile, with cues named
 *                         "name|+" (anchored) / "name|-" and an ICMT user note
 *   old_libvorbis.ogg:    saved through libvorbis, with CUE=<pos><+|-><name>
 *                         comments and one comment per user-notes line
 *                         (including lines without a '=')
 * Both are 1 second of 44100Hz stereo: a 441Hz sine on the left, silence on the right.
 * It is not part of the build; to regenerate them:
 *   gcc -o /tmp/make_old_fixtures make_old_fixtures.c $(pkg-config --cflags --libs audiofile vorbisenc vorbis ogg) -lm && /tmp/make_old_fixtures
 */
#include <audiofile.h>
#include <vorbis/vorbisenc.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define RATE 44100
#define LENGTH 44100

static float sample(int ch,int t) { return ch==0 ? 0.5f*sinf(2*M_PI*441*t/RATE) : 0.0f; }

static void writeWav(void)
{
	AFfilesetup setup=afNewFileSetup();
	afInitFileFormat(setup,AF_FILE_WAVE);
	afInitByteOrder(setup,AF_DEFAULT_TRACK,AF_BYTEORDER_LITTLEENDIAN);
	afInitChannels(setup,AF_DEFAULT_TRACK,2);
	afInitSampleFormat(setup,AF_DEFAULT_TRACK,AF_SAMPFMT_TWOSCOMP,16);
	afInitRate(setup,AF_DEFAULT_TRACK,RATE);
	afInitFrameCount(setup,AF_DEFAULT_TRACK,LENGTH);
	int markIDs[2]={0,1};
	afInitMarkIDs(setup,AF_DEFAULT_TRACK,markIDs,2);
	afInitMarkName(setup,AF_DEFAULT_TRACK,0,"verse|+");
	afInitMarkName(setup,AF_DEFAULT_TRACK,1,"chorus|-");
	const char *notes="these are the user notes";
	int miscID=1;
	afInitMiscIDs(setup,&miscID,1);
	afInitMiscType(setup,miscID,AF_MISC_ICMT);
	afInitMiscSize(setup,miscID,strlen(notes));

	remove("old_libaudiofile.wav");
	AFfilehandle h=afOpenFile("old_libaudiofile.wav","w",setup);
	afSetVirtualSampleFormat(h,AF_DEFAULT_TRACK,AF_SAMPFMT_FLOAT,32);
	float frame[2];
	for(int t=0;t<LENGTH;t++)
	{
		frame[0]=sample(0,t);
		frame[1]=sample(1,t);
		afWriteFrames(h,AF_DEFAULT_TRACK,frame,1);
	}
	afSetMarkPosition(h,AF_DEFAULT_TRACK,0,11025);
	afSetMarkPosition(h,AF_DEFAULT_TRACK,1,33075);
	afWriteMisc(h,miscID,(void *)notes,strlen(notes));
	afCloseFile(h);
	afFreeFileSetup(setup);
}

static void writeOgg(void)
{
	vorbis_info vi;
	vorbis_info_init(&vi);
	vorbis_encode_init_vbr(&vi,2,RATE,0.4f);
	vorbis_comment vc;
	vorbis_comment_init(&vc);
	vorbis_comment_add(&vc,"CUE=11025+verse");
	vorbis_comment_add(&vc,"CUE=33075-chorus");
	vorbis_comment_add(&vc,"these are the user notes");
	vorbis_comment_add(&vc,"TITLE=old ogg");

	vorbis_dsp_state vd;
	vorbis_block vb;
	vorbis_analysis_init(&vd,&vi);
	vorbis_block_init(&vd,&vb);
	ogg_stream_state os;
	ogg_stream_init(&os,12345);
	FILE *f=fopen("old_libvorbis.ogg","wb");
	ogg_page og;
	ogg_packet header,header_comm,header_code,op;
	vorbis_analysis_headerout(&vd,&vc,&header,&header_comm,&header_code);
	ogg_stream_packetin(&os,&header);
	ogg_stream_packetin(&os,&header_comm);
	ogg_stream_packetin(&os,&header_code);
	while(ogg_stream_flush(&os,&og))
	{
		fwrite(og.header,1,og.header_len,f);
		fwrite(og.body,1,og.body_len,f);
	}
	for(int pos=0;;pos+=1024)
	{
		const int n=pos+1024<=LENGTH ? 1024 : (pos<LENGTH ? LENGTH-pos : 0);
		if(n>0)
		{
			float **buf=vorbis_analysis_buffer(&vd,n);
			for(int i=0;i<n;i++)
			{
				buf[0][i]=sample(0,pos+i);
				buf[1][i]=sample(1,pos+i);
			}
		}
		vorbis_analysis_wrote(&vd,n); /* 0 at the end */
		while(vorbis_analysis_blockout(&vd,&vb)==1)
		{
			vorbis_analysis(&vb,NULL);
			vorbis_bitrate_addblock(&vb);
			while(vorbis_bitrate_flushpacket(&vd,&op))
			{
				ogg_stream_packetin(&os,&op);
				while(ogg_stream_pageout(&os,&og))
				{
					fwrite(og.header,1,og.header_len,f);
					fwrite(og.body,1,og.body_len,f);
				}
			}
		}
		if(n<=0)
			break;
	}
	while(ogg_stream_flush(&os,&og))
	{
		fwrite(og.header,1,og.header_len,f);
		fwrite(og.body,1,og.body_len,f);
	}
	fclose(f);
	ogg_stream_clear(&os);
	vorbis_block_clear(&vb);
	vorbis_dsp_clear(&vd);
	vorbis_comment_clear(&vc);
	vorbis_info_clear(&vi);
}

int main(void)
{
	writeWav();
	writeOgg();
	return 0;
}

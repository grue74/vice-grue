ffmpeg.exe in the vice-grue Windows package
===========================================

VICE runs this program to record video and sound (Snapshot > Record media,
driver FFMPEG). It is a small build of FFmpeg with only the formats VICE uses:

  mp4, mkv        H.264, H.265; AAC, MP3, AC3
  avi             MPEG-4, MPEG-1, FFV1, H.264, Theora; MP2, MP3, FLAC, PCM
  ogg             Theora; FLAC
  wav, mp3, mp2   sound only

It can't read ordinary video files. To use another ffmpeg, replace this
ffmpeg.exe with it, or delete this one: VICE then uses the ffmpeg in the PATH.

FFmpeg is a separate program, not a part of VICE. This build is under the GNU
General Public License, version 2 or later, WITHOUT ANY WARRANTY. Licence texts:
the licenses folder. It contains:

  FFmpeg 9.1        https://ffmpeg.org             GPL v2+ (as built here)
  x264 (b35605a)    https://www.videolan.org       GPL v2+
  x265 4.2          https://www.x265.org           GPL v2+
  LAME 3.100        https://lame.sourceforge.io    LGPL v2+
  libogg 1.3.6, libtheora 1.2.0  https://xiph.org  BSD

Source code: the file vice-grue-ffmpeg-9.1-source.tar on the page of the
release this package comes from, https://github.com/grue74/vice-grue/releases
It has the unmodified source archives and the build script, which is also in
the vice-grue source: tools/ffmpeg-win64/build.sh

H.264 and H.265 are covered by patents in some countries.

#!/bin/bash
# Builds the three parts of OpenCV that the reader needs (core, imgproc, features2d) for the browser.
#
#   web/engine/opencv.sh <folder>
#
# Emscripten 4.0.9 has to be on the path (emcmake). The sources come from the opencv-python package on PyPI and are checked
# against their SHA-256. The result is <folder>/lib/cmake/opencv4, which web/engine/CMakeLists.txt wants as OpenCV_DIR.
set -euo pipefail
to=$(mkdir -p "$1" && cd "$1" && pwd)
version=4.12.0.88
sha256=8b738389cede219405f6f3880b851efa3415ccd674752219377353f017d2994d

if [ ! -d "$to/src/opencv" ]; then
  curl -fsSL --retry 3 -o "$to/opencv.tar.gz" "https://files.pythonhosted.org/packages/source/o/opencv-python/opencv-python-$version.tar.gz"
  echo "$sha256  $to/opencv.tar.gz" | sha256sum -c -
  mkdir -p "$to/src"
  tar -xzf "$to/opencv.tar.gz" -C "$to/src" --strip-components=1 "opencv-python-$version/opencv"
  rm "$to/opencv.tar.gz"
fi

off() { for name in "$@"; do printf -- '-D%s=OFF ' "$name"; done; }
# OpenCV puts the names of its source files into its error messages: without the folder, or the module would differ from
# one computer to the next
flags="-msimd128 -fwasm-exceptions -ffile-prefix-map=$to/src/opencv/="
emcmake cmake -S "$to/src/opencv" -B "$to/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$to" \
  -DCMAKE_C_FLAGS="$flags" -DCMAKE_CXX_FLAGS="$flags" -DBUILD_LIST=core,imgproc,features2d \
  -DCV_ENABLE_INTRINSICS=ON -DCPU_BASELINE= -DCPU_DISPATCH= -DBUILD_ZLIB=ON \
  $(off BUILD_SHARED_LIBS ENABLE_PIC CV_TRACE BUILD_opencv_js BUILD_opencv_apps BUILD_opencv_python3 BUILD_opencv_java BUILD_JAVA \
        BUILD_TESTS BUILD_PERF_TESTS BUILD_EXAMPLES BUILD_DOCS BUILD_PACKAGE) \
  $(off WITH_1394 WITH_ADE WITH_VTK WITH_EIGEN WITH_FFMPEG WITH_GSTREAMER WITH_GTK WITH_IPP WITH_AVIF WITH_JASPER WITH_JPEG WITH_WEBP \
        WITH_OPENEXR WITH_OPENJPEG WITH_PNG WITH_TIFF WITH_IMGCODEC_HDR WITH_IMGCODEC_SUNRASTER WITH_IMGCODEC_PXM WITH_IMGCODEC_PFM \
        WITH_OPENCL WITH_OPENCLAMDFFT WITH_OPENCLAMDBLAS WITH_LAPACK WITH_ITT WITH_QUIRC WITH_PROTOBUF WITH_TBB WITH_PTHREADS_PF \
        WITH_V4L WITH_GPHOTO2 WITH_OPENGL WITH_OPENVX WITH_FLATBUFFERS WITH_KLEIDICV WITH_CAROTENE)
echo '"OpenCV 4.12.0, built by web/engine/opencv.sh\n"' > "$to/build/modules/core/version_string.inc"      # else a report with the time of day
cmake --build "$to/build" --target install

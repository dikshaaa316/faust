/************************************************************************
 FAUST Architecture File
 Copyright (C) 2003-2020 GRAME, Centre National de Creation Musicale
 ---------------------------------------------------------------------
 This Architecture section is free software; you can redistribute it
 and/or modify it under the terms of the GNU Lesser General Public License
 as published by the Free Software Foundation; either version 2.1 of
 the License, or (at your option) any later version.
 
 This program is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU Lesser General Public License for more details.
 
 You should have received a copy of the GNU Lesser General Public License
 along with this program; If not, see <http://www.gnu.org/licenses/>.
 
 EXCEPTION : As a special exception, you may create a larger work
 that contains this FAUST architecture section and distribute
 that work under terms of your choice, so long as this FAUST
 architecture section is not modified.
 ************************************************************************/

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <math.h>
#include <errno.h>
#include <time.h>
#include <sndfile.h>
#include <iostream>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>
#ifndef _WIN32
#include <libgen.h>
#endif

#include "faust/misc.h"

using namespace std;

#define BUFFER_SIZE 1024

// g++ -O3 sound2faust.cpp -lsndfile -o sound2faust

static string RemoveEnding(const string& name)
{
    const size_t match = name.rfind(".");
    return (match != string::npos) ? name.substr(0, match) : name;
}

/**
 * Extract the filename component of 'path' without mutating the caller buffer
 * or allocating an unbounded fixed-size buffer.
 */
static string extractBaseName(const char* path)
{
#ifndef _WIN32
    std::vector<char> copy(path, path + strlen(path) + 1);
    return basename(copy.data());
#else
    const string full(path);
    const size_t sep = full.find_last_of("/\\:");
    return (sep != string::npos) ? full.substr(sep + 1) : full;
#endif
}

int main(int argc, char *argv[])
{
    if (argc < 2) {
        printf("sound2faust <sound> -i (for interleaved) -o <file>\n");
        printf("Generates : 'sound_n = waveform {....}' interleaved waveform\n");
        printf("Generates : 'sound_0 = waveform {....} .... sound_x = waveform {....}' mono waveforms\n");
        printf("Generates : 'sound = (sound_0,...sound_x):((!,_),...(!,_))' processor\n");
        return 1;
    }

    const char* output = lopts(argv, "-o", "");
    long is_interleaved = isopt(argv, "-i");
    const string base_name = extractBaseName(argv[1]);
    const string ident = RemoveEnding(base_name);

    if (!base_name.empty() && isdigit(static_cast<unsigned char>(base_name[0]))) {
        printf("soundfile '%s' start with a digit, please rename it\n", base_name.c_str());
        return 0;
    }

    SF_INFO snd_info = {};
    SNDFILE* soundfile = sf_open(argv[1], SFM_READ, &snd_info);

    if (!soundfile) {
        printf("soundfile '%s' cannot be opened\n", base_name.c_str());
        return 0;
    }

    if (snd_info.channels <= 0 ||
        size_t(BUFFER_SIZE) > std::numeric_limits<size_t>::max() / size_t(snd_info.channels)) {
        fprintf(stderr, "invalid channel count %d in soundfile '%s'\n", snd_info.channels, base_name.c_str());
        sf_close(soundfile);
        return 1;
    }

    std::ofstream out_file;
    std::ostream* dst = &cout;
    if (strcmp(output, "") != 0) {
        out_file.open(output);
        if (!out_file) {
            fprintf(stderr, "cannot open output file '%s'\n", output);
            sf_close(soundfile);
            return 1;
        }
        dst = &out_file;
    }

    std::vector<double> buffer(size_t(BUFFER_SIZE) * size_t(snd_info.channels));

    char sep;

    if (is_interleaved) {

        // Generates one interleaved waveform
        *dst << ident << "_n = waveform";
        sf_count_t nbf;
        sep = '{';
        do {
            nbf = sf_readf_double(soundfile, buffer.data(), BUFFER_SIZE);
            for (sf_count_t i = 0; i < nbf * snd_info.channels; i++) {
                *dst << sep << buffer[size_t(i)];
                sep = ',';
            }

        } while (nbf == BUFFER_SIZE);
        *dst << "};" << std::endl;

    } else {

        // Generates separated mono waveforms
        for (int chan = 0; chan < snd_info.channels; chan++) {
            sf_seek(soundfile, 0, SEEK_SET);
            *dst << ident << "_" << chan << " = waveform";
            sf_count_t nbf;
            sep = '{';
            do {
                nbf = sf_readf_double(soundfile, buffer.data(), BUFFER_SIZE);
                for (sf_count_t i = 0; i < nbf * snd_info.channels; i++) {
                    if (i % snd_info.channels == chan) {
                        *dst << sep << buffer[size_t(i)];
                        sep = ',';
                    }
                }

            } while (nbf == BUFFER_SIZE);
            *dst << "};" << std::endl;
        }

        // Generates one multi-channels processor
        *dst << ident << " = ";

        sep = '(';
        for (int chan = 0; chan < snd_info.channels; chan++) {
            *dst << sep << ident << "_" << chan;
            sep = ',';
        }

        *dst << "):";

        sep = '(';
        for (int chan = 0; chan < snd_info.channels; chan++) {
            *dst << sep << "(!,_)";
            sep = ',';
        }

        *dst << ");" << std::endl;

        // And generate tables
        for (int chan = 0; chan < snd_info.channels; chan++) {
            *dst << ident << "_rtable_" << chan <<"(r) = (" << ident << "_" << chan << ",r):rdtable;" << endl;
        }
    }

    dst->flush();
    sf_close(soundfile);
    return 0;
}

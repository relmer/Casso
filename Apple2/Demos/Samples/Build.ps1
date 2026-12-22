<#
.SYNOPSIS
    Builds the sample disks from the sources in Source\.

.DESCRIPTION
    The disks a new user opens while following Casso Explorer's walkthroughs,
    built only from Casso's sources. No disk has Apple's DOS, ProDOS,
    BASIC.SYSTEM, boot blocks or any other Apple code on it.

      ProDOS Samples.po         ProDOS 800K data disk: BASIC, PICTURES,
                                SOURCE, PROGRAMS and TEXT folders
      DOS 3.3 Sampler.dsk       DOS 3.3 catalog disk with no DOS on tracks
                                0 to 2. CassoCli's direct-boot loader and
                                title.a65 there put the cassowary picture
                                on the screen
      Disk Inspector Sampler.woz
                                WOZ disk with a sector whose data checksum
                                fails, a written half track, a long sync run
                                and a flux track whose timing varies
      Hard Disk Sampler.hdv     ProDOS 5M hard disk image, not bootable
      Samples.zip               The ProDOS and DOS 3.3 disks

    The cassowary pictures come from ..\CassoRocks. The ZIP is stored rather
    than compressed, and its entries have a fixed time, so a rebuild matches
    the committed file byte for byte.

.PARAMETER Force
    Accepted so every demo folder's Build.ps1 takes the same parameters.
    Every build is a full one.

.PARAMETER Configuration
    Which CassoCli build to use. Default: Release.
#>
[CmdletBinding()]
param(
    [switch]$Force,
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..\..')).Path
$cli      = Join-Path $repoRoot "x64\$Configuration\CassoCli.exe"
$src      = Join-Path $PSScriptRoot 'Source'
$pics     = Join-Path $PSScriptRoot '..\CassoRocks'
$work     = Join-Path ([IO.Path]::GetTempPath()) ('CassoSamples-' + [guid]::NewGuid().ToString('N'))

if (-not (Test-Path $cli))
{
    throw "CassoCli.exe not found at $cli. Run scripts/Build.ps1 first."
}



Add-Type -Language CSharp -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

//  Edits a WOZ 2 image in place: the creator, a data field with a bad
//  checksum, a long sync run, a written half track and a flux track whose
//  timing varies. The tracks are laid out again and the CRC recomputed.
public static class CassoSampleWoz
{
    const int kBlock = 512;

    public static void Apply (string path, string creator, int badTrack, int syncTrack, int syncNibbles,
                              int halfTrackIndex, int halfTrackSource, int fluxTrack, double fluxDepth)
    {
        byte[]                    file   = File.ReadAllBytes (path);
        var                       chunks = new List<KeyValuePair<string, byte[]>> ();
        byte[]                    info   = null;
        byte[]                    tmap   = null;
        byte[]                    trks   = null;
        byte[]                    flux   = null;
        int                       offset = 12;

        while (offset < file.Length)
        {
            string  id   = Encoding.ASCII.GetString (file, offset, 4);
            int     size = BitConverter.ToInt32 (file, offset + 4);
            byte[]  data = new byte[size];

            Array.Copy (file, offset + 8, data, 0, size);
            chunks.Add (new KeyValuePair<string, byte[]> (id, data));

            if (id == "INFO") info = data;
            if (id == "TMAP") tmap = data;
            if (id == "TRKS") trks = data;
            if (id == "FLUX") flux = data;

            offset += 8 + size;
        }

        if (info == null || tmap == null || trks == null || flux == null || chunks.Count != 4)
        {
            throw new InvalidDataException ("expected INFO, TMAP, TRKS and FLUX only");
        }

        //  Every track's bytes, by TRKS index.
        var  tracks = new byte[160][];
        var  counts = new int[160];

        for (int i = 0; i < 160; i++)
        {
            int  start  = BitConverter.ToUInt16 (trks, i * 8);
            int  blocks = BitConverter.ToUInt16 (trks, i * 8 + 2);

            counts[i] = BitConverter.ToInt32 (trks, i * 8 + 4);

            if (blocks > 0)
            {
                tracks[i] = new byte[blocks * kBlock];
                Array.Copy (file, start * kBlock, tracks[i], 0, blocks * kBlock);
            }
        }

        byte[]  name = Encoding.ASCII.GetBytes (creator.PadRight (32));

        Array.Copy (name, 0, info, 5, 32);

        BreakChecksum (tracks, counts, tmap[badTrack * 4]);
        InsertSync    (tracks, counts, tmap[syncTrack * 4], syncNibbles);
        AddHalfTrack  (tracks, counts, tmap, halfTrackIndex, tmap[halfTrackSource * 4]);
        VaryTiming    (tracks, counts, flux[fluxTrack * 4], fluxDepth);

        File.WriteAllBytes (path, Write (file, info, tmap, flux, tracks, counts));
    }



    static bool[] ToBits (byte[] data, int count)
    {
        var  bits = new bool[count];

        for (int i = 0; i < count; i++)
        {
            bits[i] = (data[i >> 3] & (0x80 >> (i & 7))) != 0;
        }

        return bits;
    }



    static byte[] ToBytes (IList<bool> bits)
    {
        var  data = new byte[(bits.Count + 7) / 8];

        for (int i = 0; i < bits.Count; i++)
        {
            if (bits[i]) data[i >> 3] |= (byte) (0x80 >> (i & 7));
        }

        return data;
    }



    //  The nibbles in a track, as (first bit, value) pairs, read the way the
    //  drive's shift register reads them.
    static List<int[]> FindNibbles (bool[] bits)
    {
        var  nibbles = new List<int[]> ();
        int  value   = 0;
        int  start   = 0;

        for (int i = 0; i < bits.Length; i++)
        {
            if (value == 0 && !bits[i]) continue;
            if (value == 0) start = i;

            value = (value << 1) | (bits[i] ? 1 : 0);

            if ((value & 0x80) != 0)
            {
                nibbles.Add (new[] { start, value });
                value = 0;
            }
        }

        return nibbles;
    }



    static int FindPrologue (List<int[]> nibbles, int third, int occurrence)
    {
        for (int i = 0; i + 2 < nibbles.Count; i++)
        {
            if (nibbles[i][1] == 0xD5 && nibbles[i + 1][1] == 0xAA && nibbles[i + 2][1] == third && occurrence-- == 0)
            {
                return i;
            }
        }

        throw new InvalidDataException ("prologue not found");
    }



    //  One nibble of the second data field changed to another valid nibble,
    //  so the field decodes with a checksum that fails.
    static void BreakChecksum (byte[][] tracks, int[] counts, int index)
    {
        bool[]  bits    = ToBits (tracks[index], counts[index]);
        var     nibbles = FindNibbles (bits);
        int[]   target  = nibbles[FindPrologue (nibbles, 0xAD, 1) + 3 + 20];
        int     value   = (target[1] == 0x96) ? 0x97 : 0x96;

        for (int i = 0; i < 8; i++)
        {
            bits[target[0] + i] = (value & (0x80 >> i)) != 0;
        }

        Store (tracks, counts, index, bits);
    }



    //  Ten-bit sync nibbles before the first address field.
    static void InsertSync (byte[][] tracks, int[] counts, int index, int count)
    {
        var  bits  = new List<bool> (ToBits (tracks[index], counts[index]));
        int  at    = FindNibbles (bits.ToArray ())[FindPrologue (FindNibbles (bits.ToArray ()), 0x96, 0)][0];
        var  sync  = new List<bool> ();

        for (int n = 0; n < count; n++)
        {
            for (int i = 0; i < 10; i++) sync.Add (i < 8);
        }

        bits.InsertRange (at, sync);
        Store (tracks, counts, index, bits.ToArray ());
    }



    static void AddHalfTrack (byte[][] tracks, int[] counts, byte[] tmap, int quarter, int source)
    {
        int  index = 0;

        while (tracks[index] != null) index++;

        tracks[index] = (byte[]) tracks[source].Clone ();
        counts[index] = counts[source];
        tmap[quarter] = (byte) index;
    }



    //  The middle third of a flux track a little faster, then a little
    //  slower, in one smooth swing.
    static void VaryTiming (byte[][] tracks, int[] counts, int index, double depth)
    {
        var  intervals = new List<int> ();
        var  data      = new List<byte> ();
        int  total     = 0;

        for (int i = 0; i < counts[index]; i++)
        {
            total += tracks[index][i];

            if (tracks[index][i] != 255)
            {
                intervals.Add (total);
                total = 0;
            }
        }

        int  first = intervals.Count / 3;
        int  span  = intervals.Count / 3;

        for (int i = 0; i < intervals.Count; i++)
        {
            int  value = intervals[i];

            if (i >= first && i < first + span)
            {
                value = (int) Math.Round (value * (1.0 + depth * Math.Sin (2.0 * Math.PI * (i - first) / span)));
            }

            while (value >= 255)
            {
                data.Add (255);
                value -= 255;
            }

            data.Add ((byte) value);
        }

        counts[index] = data.Count;
        tracks[index] = Pad (data.ToArray ());
    }



    static void Store (byte[][] tracks, int[] counts, int index, bool[] bits)
    {
        counts[index] = bits.Length;
        tracks[index] = Pad (ToBytes (bits));
    }



    static byte[] Pad (byte[] data)
    {
        var  padded = new byte[(data.Length + kBlock - 1) / kBlock * kBlock];

        Array.Copy (data, padded, data.Length);
        return padded;
    }



    static byte[] Write (byte[] original, byte[] info, byte[] tmap, byte[] flux, byte[][] tracks, int[] counts)
    {
        var   output     = new MemoryStream ();
        var   entries    = new byte[160 * 8];
        var   body       = new MemoryStream ();
        int   block      = 3;
        int   largestBit = 0;
        int   largestFlx = 0;
        var   fluxSet    = new HashSet<int> ();

        foreach (byte b in flux) if (b != 0xFF) fluxSet.Add (b);

        for (int i = 0; i < 160; i++)
        {
            if (tracks[i] == null) continue;

            int  blocks = tracks[i].Length / kBlock;

            BitConverter.GetBytes ((ushort) block).CopyTo (entries, i * 8);
            BitConverter.GetBytes ((ushort) blocks).CopyTo (entries, i * 8 + 2);
            BitConverter.GetBytes (counts[i]).CopyTo (entries, i * 8 + 4);
            body.Write (tracks[i], 0, tracks[i].Length);
            block += blocks;

            if (fluxSet.Contains (i)) largestFlx = Math.Max (largestFlx, blocks);
            else                      largestBit = Math.Max (largestBit, blocks);
        }

        BitConverter.GetBytes ((ushort) largestBit).CopyTo (info, 44);
        BitConverter.GetBytes ((ushort) block).CopyTo (info, 46);
        BitConverter.GetBytes ((ushort) largestFlx).CopyTo (info, 48);

        output.Write (original, 0, 12);
        WriteChunk (output, "INFO", info);
        WriteChunk (output, "TMAP", tmap);

        var  trks = new MemoryStream ();

        trks.Write (entries, 0, entries.Length);
        body.WriteTo (trks);
        WriteChunk (output, "TRKS", trks.ToArray ());
        WriteChunk (output, "FLUX", flux);

        byte[]  bytes = output.ToArray ();

        BitConverter.GetBytes (Crc32 (bytes, 12)).CopyTo (bytes, 8);
        return bytes;
    }



    static void WriteChunk (Stream output, string id, byte[] data)
    {
        output.Write (Encoding.ASCII.GetBytes (id), 0, 4);
        output.Write (BitConverter.GetBytes (data.Length), 0, 4);
        output.Write (data, 0, data.Length);
    }



    static uint Crc32 (byte[] data, int start)
    {
        uint  crc = 0xFFFFFFFF;

        for (int i = start; i < data.Length; i++)
        {
            crc ^= data[i];

            for (int k = 0; k < 8; k++)
            {
                crc = ((crc & 1) != 0) ? (crc >> 1) ^ 0xEDB88320 : crc >> 1;
            }
        }

        return ~crc;
    }
}
'@



#  A copy of a text source with LF line endings, so the disks are the same
#  whichever line endings the checkout has.
function Get-Source ([string] $name, [string] $as = $name)
{
    $path = Join-Path $work $as
    $text = [IO.File]::ReadAllText((Join-Path $src $name)).Replace("`r`n", "`n")

    [IO.File]::WriteAllText($path, $text)
    return $path
}



function Invoke-Cli
{
    $output = & $cli @args 2>&1

    if ($LASTEXITCODE -ne 0)
    {
        throw "CassoCli $($args -join ' ') failed ($LASTEXITCODE): $output"
    }
}



#  BASIC, PICTURES, SOURCE, PROGRAMS and TEXT, the same on the 800K disk and
#  the hard disk.
function Add-ProDosFolders ([string] $image)
{
    foreach ($folder in 'BASIC', 'PICTURES', 'SOURCE', 'PROGRAMS', 'TEXT')
    {
        Invoke-Cli disk mkdir $image $folder
    }

    Invoke-Cli disk put $image (Get-Source 'hello.bas.txt') --as BASIC/HELLO --basic
    Invoke-Cli disk put $image (Get-Source 'guess.int.txt') --as BASIC/GUESS --basic --type INT
    Invoke-Cli disk put $image (Join-Path $pics 'cassowary.hgr') --as PICTURES/CASSOWARY --type BIN --load '$2000'
    Invoke-Cli disk put $image (Join-Path $pics 'cassowary-mono.hgr') --as PICTURES/CASSOWARY.MONO --type BIN --load '$2000'
    Invoke-Cli disk put $image $dhgr --as PICTURES/CASSOWARY.DHGR --type BIN --load '$2000'
    Invoke-Cli disk put $image $merlin --as SOURCE/HELLO.S
    Invoke-Cli disk put $image $hello --as PROGRAMS/HELLO --type BIN --load '$6000'
    Invoke-Cli disk put $image (Get-Source 'ABOUT.txt') --as TEXT/ABOUT --type TXT --text
    Invoke-Cli disk put $image (Get-Source 'CASSOWARY.txt') --as TEXT/CASSOWARY --type TXT --text
}



#  The DOS 3.3 files, on the sampler and the WOZ disk.
function Add-Dos33Files ([string] $image)
{
    Invoke-Cli disk put $image (Get-Source 'hello.bas.txt') --as HELLO --basic --type A
    Invoke-Cli disk put $image (Get-Source 'guess.int.txt') --as GUESS --basic --type I
    Invoke-Cli disk put $image (Get-Source 'CASSOWARY.txt') --as CASSOWARY --type T --text
    Invoke-Cli disk put $image $hello --as HELLO.OBJ --type B --load '$6000'
    Invoke-Cli disk put $image (Join-Path $pics 'cassowary.hgr') --as PICTURE --type B --load '$2000'
}



New-Item -ItemType Directory -Path $work | Out-Null

try
{
    $hello  = Join-Path $work 'HELLO.bin'
    $title  = Join-Path $work 'title.bin'
    $boot   = Join-Path $work 'boot.bin'
    $dhgr   = Join-Path $work 'CASSOWARY.DHGR.bin'

    & $cli as65 (Join-Path $src 'hello.a65') -o $hello -q | Out-Null
    & $cli as65 (Join-Path $src 'title.a65') -o $title -q | Out-Null

    if (-not (Test-Path $hello) -or -not (Test-Path $title))
    {
        throw 'Assembly produced no output.'
    }

    #  The title code, padded to its page, then the picture at $2000.
    $titleBytes = [IO.File]::ReadAllBytes($title)
    $payload    = New-Object byte[] (256 + 8192)

    [Array]::Copy($titleBytes, $payload, $titleBytes.Length)
    [Array]::Copy([IO.File]::ReadAllBytes((Join-Path $pics 'cassowary.hgr')), 0, $payload, 256, 8192)
    [IO.File]::WriteAllBytes($boot, $payload)

    #  A double hi-res file is the auxiliary half, then the main half.
    [IO.File]::WriteAllBytes($dhgr, [byte[]] ([IO.File]::ReadAllBytes((Join-Path $pics 'dhgr-cassowary-aux.bin')) +
                                              [IO.File]::ReadAllBytes((Join-Path $pics 'dhgr-cassowary-main.bin'))))
    $merlin = Get-Source 'hello.merlin.S' 'HELLO.S.Merlin.txt'

    #  ProDOS 800K data disk.
    $po = Join-Path $work 'ProDOS Samples.po'

    Invoke-Cli disk create $po --format prodos --size 800K --volume SAMPLES
    Add-ProDosFolders $po

    #  DOS 3.3 sampler: a catalog disk, then tracks 0 to 3 from a direct-boot
    #  disk of the title payload. The catalog reserves tracks 0 to 2, and
    #  track 3 is marked used here; no file is on it yet.
    $dsk     = Join-Path $work 'DOS 3.3 Sampler.dsk'
    $bootDsk = Join-Path $work 'boot.dsk'

    Invoke-Cli disk create $dsk --format dos33
    Add-Dos33Files $dsk
    Invoke-Cli disk create $bootDsk --boot $boot --load '$1F00'

    $catalog  = [IO.File]::ReadAllBytes($dsk)
    $loader   = [IO.File]::ReadAllBytes($bootDsk)
    $bitmap   = 17 * 4096 + 0x38 + 3 * 4

    if ($catalog[$bitmap] -ne 0xFF -or $catalog[$bitmap + 1] -ne 0xFF)
    {
        throw 'Track 3 of the DOS 3.3 sampler is in use.'
    }

    [Array]::Copy($loader, $catalog, 4 * 4096)
    $catalog[$bitmap]     = 0
    $catalog[$bitmap + 1] = 0
    [IO.File]::WriteAllBytes($dsk, $catalog)

    #  WOZ disk for the Disk Inspector.
    $woz = Join-Path $work 'Disk Inspector Sampler.woz'

    Invoke-Cli disk create $woz --format dos33 --flux 30
    Add-Dos33Files $woz
    [CassoSampleWoz]::Apply($woz, 'Casso', 19, 10, 600, 25 * 4 + 2, 25, 30, 0.08)

    #  ProDOS hard disk image.
    $hdv = Join-Path $work 'Hard Disk Sampler.hdv'

    Invoke-Cli disk create $hdv --format prodos --size 5M --volume HARDDISK
    Add-ProDosFolders $hdv

    #  The ZIP, stored with a fixed time.
    Add-Type -AssemblyName System.IO.Compression

    $zip    = Join-Path $work 'Samples.zip'
    $stream = [IO.File]::Open($zip, [IO.FileMode]::Create)
    $time   = [DateTimeOffset]::new(2026, 1, 1, 0, 0, 0, [TimeSpan]::Zero)

    try
    {
        $archive = [IO.Compression.ZipArchive]::new($stream, [IO.Compression.ZipArchiveMode]::Create)

        foreach ($file in $po, $dsk)
        {
            $entry               = $archive.CreateEntry((Split-Path $file -Leaf), [IO.Compression.CompressionLevel]::NoCompression)
            $entry.LastWriteTime = $time
            $out                 = $entry.Open()
            $bytes               = [IO.File]::ReadAllBytes($file)

            $out.Write($bytes, 0, $bytes.Length)
            $out.Dispose()
        }

        $archive.Dispose()
    }
    finally
    {
        $stream.Dispose()
    }

    foreach ($file in $po, $dsk, $woz, $hdv, $zip)
    {
        Copy-Item $file $PSScriptRoot -Force
        Write-Host "Wrote $(Split-Path $file -Leaf)"
    }
}
finally
{
    Remove-Item $work -Recurse -Force -ErrorAction SilentlyContinue
}

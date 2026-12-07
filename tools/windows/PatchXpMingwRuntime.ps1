param(
    [Parameter(Mandatory = $true)]
    [string]$Path
)

$ErrorActionPreference = "Stop"

function Read-UInt16 {
    param([byte[]]$Bytes, [int]$Offset)
    return [BitConverter]::ToUInt16($Bytes, $Offset)
}

function Read-UInt32 {
    param([byte[]]$Bytes, [int]$Offset)
    return [BitConverter]::ToUInt32($Bytes, $Offset)
}

function Read-PeString {
    param([byte[]]$Bytes, [int]$Offset)

    $end = $Offset
    while ($end -lt $Bytes.Length -and $Bytes[$end] -ne 0) {
        $end++
    }
    if ($end -eq $Bytes.Length) {
        throw "Unterminated PE string at file offset 0x$($Offset.ToString('X'))"
    }
    return [Text.Encoding]::ASCII.GetString($Bytes, $Offset, $end - $Offset)
}

function Convert-RvaToOffset {
    param(
        [byte[]]$Bytes,
        [object[]]$Sections,
        [uint32]$Rva
    )

    foreach ($section in $Sections) {
        $span = [Math]::Max($section.VirtualSize, $section.RawSize)
        if ($Rva -ge $section.VirtualAddress -and
            $Rva -lt ($section.VirtualAddress + $span)) {
            $offset = [long]$section.RawOffset +
                ($Rva - $section.VirtualAddress)
            if ($offset -ge $Bytes.Length) {
                break
            }
            return [int]$offset
        }
    }
    throw "RVA 0x$($Rva.ToString('X')) is not backed by a PE section"
}

try {
    $bytes = [IO.File]::ReadAllBytes((Resolve-Path -LiteralPath $Path))
    if ($bytes.Length -lt 64 -or $bytes[0] -ne 0x4D -or $bytes[1] -ne 0x5A) {
        throw "$Path is not a PE image"
    }

    $peOffset = Read-UInt32 $bytes 0x3C
    if ((Read-UInt32 $bytes $peOffset) -ne 0x00004550) {
        throw "$Path has an invalid PE signature"
    }

    $coffOffset = $peOffset + 4
    $machine = Read-UInt16 $bytes $coffOffset
    $sectionCount = Read-UInt16 $bytes ($coffOffset + 2)
    $optionalSize = Read-UInt16 $bytes ($coffOffset + 16)
    $optionalOffset = $coffOffset + 20
    if ($machine -ne 0x014C -or
        (Read-UInt16 $bytes $optionalOffset) -ne 0x010B) {
        throw "$Path is not a PE32/i386 image"
    }

    $importRva = Read-UInt32 $bytes ($optionalOffset + 96 + 8)
    $sectionTable = $optionalOffset + $optionalSize
    $sections = @()
    for ($index = 0; $index -lt $sectionCount; $index++) {
        $sectionOffset = $sectionTable + ($index * 40)
        $sections += [PSCustomObject]@{
            VirtualSize = Read-UInt32 $bytes ($sectionOffset + 8)
            VirtualAddress = Read-UInt32 $bytes ($sectionOffset + 12)
            RawSize = Read-UInt32 $bytes ($sectionOffset + 16)
            RawOffset = Read-UInt32 $bytes ($sectionOffset + 20)
        }
    }

    $descriptor = Convert-RvaToOffset $bytes $sections $importRva
    $matches = @()
    $oldImport = "GetDynamicTimeZoneInformation"
    $newImport = "GetTimeZoneInformation"
    while ($descriptor + 20 -le $bytes.Length) {
        $originalThunk = Read-UInt32 $bytes $descriptor
        $timestamp = Read-UInt32 $bytes ($descriptor + 4)
        $forwarder = Read-UInt32 $bytes ($descriptor + 8)
        $nameRva = Read-UInt32 $bytes ($descriptor + 12)
        $firstThunk = Read-UInt32 $bytes ($descriptor + 16)
        if (($originalThunk -bor $timestamp -bor $forwarder -bor
                $nameRva -bor $firstThunk) -eq 0) {
            break
        }

        $moduleOffset = Convert-RvaToOffset $bytes $sections $nameRva
        $moduleName = Read-PeString $bytes $moduleOffset
        $thunkRva = if ($originalThunk -ne 0) {
            $originalThunk
        } else {
            $firstThunk
        }
        $thunkOffset = Convert-RvaToOffset $bytes $sections $thunkRva
        while ($thunkOffset + 4 -le $bytes.Length) {
            $thunk = Read-UInt32 $bytes $thunkOffset
            if ($thunk -eq 0) {
                break
            }
            if (($thunk -band [uint32]::Parse("2147483648")) -eq 0) {
                $importOffset = Convert-RvaToOffset $bytes $sections $thunk
                $symbol = Read-PeString $bytes ($importOffset + 2)
                if ($moduleName -ieq "KERNEL32.dll" -and
                    $symbol -ceq $oldImport) {
                    $matches += $importOffset + 2
                }
            }
            $thunkRva += 4
            $thunkOffset += 4
        }
        $descriptor += 20
    }

    if ($matches.Count -eq 0) {
        Write-Output "XP runtime import already compatible: $(Split-Path -Leaf $Path)"
        exit 0
    }
    if ($matches.Count -ne 1) {
        throw "Expected one $oldImport import, found $($matches.Count)"
    }

    $offset = $matches[0]
    $replacement = [Text.Encoding]::ASCII.GetBytes($newImport)
    for ($index = 0; $index -le $oldImport.Length; $index++) {
        if ($index -lt $replacement.Length) {
            $bytes[$offset + $index] = $replacement[$index]
        } else {
            $bytes[$offset + $index] = 0
        }
    }
    [IO.File]::WriteAllBytes($Path, $bytes)
    Write-Output "Patched $(Split-Path -Leaf $Path): $oldImport -> $newImport"
}
catch {
    [Console]::Error.WriteLine("XP runtime patch failed: $_")
    exit 1
}

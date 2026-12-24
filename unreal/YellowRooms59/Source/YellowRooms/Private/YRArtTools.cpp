#include "YRArtTools.h"

#if WITH_EDITOR
#include "Async/ParallelFor.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/Archive.h"
#include "YRRelief.h"

#include <atomic>
#endif

int32 UYRArtTools::WriteSurfaceMaps(const FString& Folder, int32 Most)
{
#if WITH_EDITOR
	const std::vector<yrart::SurfaceArt>& All = yrart::Surfaces();
	const int32 Count = static_cast<int32>(All.size());
	const int32 Side = FMath::Clamp(static_cast<int32>(FMath::RoundUpToPowerOfTwo(static_cast<uint32>(FMath::Max(Most, 1)))), 512, 4096);
	IFileManager::Get().MakeDirectory(*Folder, true);
	// a surface at 4K takes about half a gigabyte while it is drawn: not one on every core
	const int32 Workers = FMath::Clamp(FPlatformMisc::NumberOfCores(), 1, Side > 2048 ? 4 : 8);
	std::atomic<int32> Next{0}, Done{0};
	ParallelFor(Workers, [&](int32)
	{
		for (int32 K = Next++; K < Count; K = Next++)
		{
			// written last, with what was asked for: a surface that was interrupted is drawn again
			const FString Mark = FPaths::Combine(Folder, FString::Printf(TEXT("%s_%d.done"), ANSI_TO_TCHAR(All[static_cast<size_t>(K)].name), Side));
			if (IFileManager::Get().FileExists(*Mark)) { ++Done; continue; }
			std::vector<yrart::SurfaceFile> Files = yrart::SurfaceFiles(K, Side);
			bool bOk = !Files.empty();
			for (yrart::SurfaceFile& File : Files)
			{
				const TUniquePtr<FArchive> Out(IFileManager::Get().CreateFileWriter(*FPaths::Combine(Folder, FString(ANSI_TO_TCHAR(File.name.c_str())))));
				if (Out) Out->Serialize(File.bytes.data(), static_cast<int64>(File.bytes.size()));
				bOk = Out && Out->Close() && bOk;
			}
			if (bOk && FFileHelper::SaveStringToFile(TEXT("1"), *Mark)) { ++Done; }
		}
	});
	return Done;
#else
	return 0;
#endif
}

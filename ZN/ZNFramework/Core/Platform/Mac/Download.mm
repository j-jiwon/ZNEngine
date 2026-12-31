#include "ZNFramework/Core/ZNDownload.h"
#import <Foundation/Foundation.h>

ZNFramework::DownloadResult ZNFramework::Download(const std::string& url, std::vector<uint8>& bytes)
{
	bytes.clear();
	__block NSInteger status = 0;
	@autoreleasepool
	{
		NSURL* address = [NSURL URLWithString:[NSString stringWithUTF8String:url.c_str()]];
		if (!address || ![address.scheme isEqualToString:@"https"])
			return DownloadResult::Failed;
		NSMutableURLRequest* request = [NSMutableURLRequest requestWithURL:address cachePolicy:NSURLRequestUseProtocolCachePolicy timeoutInterval:8.0];
		[request setValue:@"GlobeViewer/1.0" forHTTPHeaderField:@"User-Agent"];

		__block NSData* found = nil;
		dispatch_semaphore_t done = dispatch_semaphore_create(0);
		[[[NSURLSession sharedSession] dataTaskWithRequest:request completionHandler:^(NSData* data, NSURLResponse* response, NSError* error) {
			if (!error && [response isKindOfClass:[NSHTTPURLResponse class]])
				status = ((NSHTTPURLResponse*)response).statusCode;
			if (status == 200)
				found = data;
			dispatch_semaphore_signal(done);
		}] resume];
		dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);   // the request has its own limit

		const uint8* first = static_cast<const uint8*>(found.bytes);
		if (found.length > 0)
			bytes.assign(first, first + found.length);
	}
	return !bytes.empty() ? DownloadResult::Done : status == 404 ? DownloadResult::NotThere : DownloadResult::Failed;
}

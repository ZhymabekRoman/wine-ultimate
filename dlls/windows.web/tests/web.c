/*
 * Copyright (C) 2024 Mohamad Al-Jaf
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA 02110-1301, USA
 */
#define COBJMACROS
#include <stdarg.h>

#include "windef.h"
#include "winbase.h"
#include "winstring.h"

#include "roapi.h"

#define WIDL_using_Windows_Foundation
#define WIDL_using_Windows_Foundation_Collections
#include "windows.foundation.h"
#define WIDL_using_Windows_Data_Json
#include "windows.data.json.h"

#include "wine/test.h"
#include "wine/winrt_tracker_face.h"

#define check_interface( obj, iid ) check_interface_( __LINE__, obj, iid )
static void check_interface_( unsigned int line, void *obj, const IID *iid )
{
    IUnknown *iface = obj;
    IUnknown *unk;
    HRESULT hr;

    hr = IUnknown_QueryInterface( iface, iid, (void **)&unk );
    ok_(__FILE__, line)( hr == S_OK, "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr) && unk)
        IUnknown_Release( unk );
}

/* -------------------------------------------------------------------------
 * Windows.Web.Http
 * ------------------------------------------------------------------------- */

static const GUID IID_web_IClosable = {0x30d5a829, 0x7fa4, 0x4026, {0x83, 0xbb, 0xd7, 0x5b, 0xae, 0x4e, 0xa9, 0x9e}};
static const GUID IID_IStringable_local = {0x96369f54, 0x8eb6, 0x48f0, {0xab, 0xce, 0xc1, 0xb2, 0x11, 0xe6, 0x27, 0xc3}};

static const GUID IID_IHttpClient = {0x7fda1151, 0x3574, 0x4880, {0xa8, 0xba, 0xe6, 0xb1, 0xe0, 0x06, 0x1f, 0x3d}};
static const GUID IID_IHttpClient2 = {0xcdd83348, 0xe8b7, 0x4cec, {0xb1, 0xb0, 0xdc, 0x45, 0x5f, 0xe7, 0x2c, 0x92}};
static const GUID IID_IHttpClientFactory = {0xc30c4eca, 0xe3fa, 0x4f99, {0xaf, 0xb4, 0x63, 0xcc, 0x65, 0x00, 0x94, 0x62}};

static const GUID IID_IHttpRequestMessage = {0xf5762b3c, 0x74d4, 0x4811, {0xb5, 0xdc, 0x9f, 0x8b, 0x4e, 0x2f, 0x9a, 0xbf}};
static const GUID IID_IHttpRequestMessageFactory = {0x5bac994e, 0x3886, 0x412e, {0xae, 0xc3, 0x52, 0xec, 0x7f, 0x25, 0x61, 0x6f}};

static const GUID IID_IHttpResponseMessage = {0xfee200fb, 0x8664, 0x44e0, {0x95, 0xd9, 0x42, 0x69, 0x61, 0x99, 0xbf, 0xfc}};
static const GUID IID_IHttpResponseMessageFactory = {0x52a8af99, 0xf095, 0x43da, {0xb6, 0x0f, 0x7c, 0xfc, 0x2b, 0xc7, 0xea, 0x2f}};

static const GUID IID_IHttpContent = {0x6b14a441, 0xfba7, 0x4bd2, {0xaf, 0x0a, 0x83, 0x9d, 0xe7, 0xc2, 0x95, 0xda}};
static const GUID IID_IHttpStringContentFactory = {0x46649d5b, 0x2e93, 0x48eb, {0x8e, 0x61, 0x19, 0x67, 0x78, 0x78, 0xe5, 0x7f}};

static const GUID IID_IHttpMethod = {0x728d4022, 0x700d, 0x4fe0, {0xaf, 0xa5, 0x40, 0x29, 0x9c, 0x58, 0xdb, 0xfd}};
static const GUID IID_IHttpMethodFactory = {0x3c51d10d, 0x36d7, 0x40f8, {0xa8, 0x6d, 0xe7, 0x59, 0xca, 0xf2, 0xf8, 0x3f}};
static const GUID IID_IHttpMethodStatics = {0x64d171f0, 0xd99a, 0x4153, {0x8d, 0xc6, 0xd6, 0x8c, 0xc4, 0xcc, 0xe3, 0x17}};

static const GUID IID_IHttpRequestHeaderCollection = {0xaf40329b, 0xb544, 0x469b, {0x86, 0xb9, 0xac, 0x3d, 0x46, 0x6f, 0xea, 0x36}};
static const GUID IID_IHttpResponseHeaderCollection = {0x7a990969, 0xfa3f, 0x41ed, {0xaa, 0xc6, 0xbf, 0x95, 0x79, 0x75, 0xc1, 0x6b}};
static const GUID IID_IHttpContentHeaderCollection = {0x40612a44, 0x47ae, 0x4b7e, {0x91, 0x24, 0x69, 0x62, 0x8b, 0x64, 0xaa, 0x18}};

static const GUID IID_IAsyncOperationWithProgress_HttpResponseMessage_HttpProgress =
    {0x342ec4a0, 0xb09d, 0x55de, {0x9a, 0x07, 0x54, 0xa0, 0x19, 0x4d, 0xb4, 0x8c}};

static const GUID IID_Bogus_test =
    {0xdeadbeef, 0x1234, 0x5678, {0x9a, 0xbc, 0xde, 0xf0, 0x11, 0x22, 0x33, 0x44}};
static const GUID IID_IMap_HSTRING_HSTRING_h =
    {0xf6d1f700, 0x49c2, 0x52ae, {0x81, 0x54, 0x82, 0x6f, 0x99, 0x08, 0x77, 0x3c}};
static const GUID IID_IIterable_KVP_HSTRING_HSTRING_h =
    {0xe9bdaaf0, 0xcbf6, 0x5c72, {0xbe, 0x90, 0x29, 0xcb, 0xf3, 0xa1, 0x31, 0x9b}};
static const GUID IID_IMapView_HSTRING_HSTRING_h =
    {0xac7f26f2, 0xfeb7, 0x5b2a, {0x8a, 0xc4, 0x34, 0x5b, 0xc6, 0x2c, 0xae, 0xde}};
static const GUID IID_http_headers_iterator =
    {0xc312da8d, 0xc82f, 0x51c9, {0xb7, 0x05, 0x5a, 0x26, 0xd5, 0x2f, 0xbe, 0xe6}};
static const GUID IID_IKVP_HSTRING_HSTRING =
    {0x60310303, 0x49c5, 0x52e6, {0xab, 0xc6, 0xa9, 0xb3, 0x6e, 0xcc, 0xc7, 0x16}};
static const GUID IID_IIterator_KVP_HSTRING_HSTRING =
    {0x05eb86f1, 0x7140, 0x5517, {0xb8, 0x8d, 0xcb, 0xae, 0xbe, 0x57, 0xe6, 0xb1}};
static const GUID IID_IHttpCacheDirectiveHeaderValueCollection =
    {0x9a586b89, 0xd5d0, 0x4fbe, {0xbd, 0x9d, 0xb5, 0xb3, 0x63, 0x68, 0x11, 0xb4}};
static const GUID IID_IHttpCredentialsHeaderValue =
    {0xc34cc3cb, 0x542e, 0x4177, {0xa6, 0xc7, 0xb6, 0x74, 0xce, 0x19, 0x3f, 0xbf}};
static const GUID IID_IHttpCredentialsHeaderValueFactory =
    {0xf21d9e91, 0x4d1c, 0x4182, {0xbf, 0xd1, 0x34, 0x47, 0x0a, 0x62, 0xf9, 0x50}};
static const GUID IID_IHttpCredentialsHeaderValueStatics =
    {0xa69b2be6, 0xce8c, 0x4443, {0xa3, 0x5a, 0x1b, 0x72, 0x7b, 0x13, 0x10, 0x36}};
static const GUID IID_IHttpStreamContentFactory =
    {0xd799228c, 0xc766, 0x4633, {0xae, 0x29, 0x96, 0x4a, 0x29, 0x63, 0x77, 0xab}};
static const GUID IID_IHttpBufferContentFactory =
    {0xbc20c193, 0xc41f, 0x4ff7, {0x91, 0x23, 0x64, 0x35, 0x73, 0x6e, 0xad, 0xc2}};
static const GUID IID_web_IHttpBaseProtocolFilter =
    {0x71c89b09, 0xe131, 0x4b54, {0xa5, 0x3c, 0xeb, 0x43, 0xff, 0x37, 0xe9, 0xbb}};
static const GUID IID_web_IHttpBaseProtocolFilter2 =
    {0x2ec30013, 0x9427, 0x4900, {0xa0, 0x17, 0xfa, 0x7d, 0xa3, 0xb5, 0xc9, 0xae}};
static const GUID IID_web_IHttpBaseProtocolFilter3 =
    {0xd43f4d4c, 0xbd42, 0x43ae, {0x87, 0x17, 0xad, 0x2c, 0x8f, 0x4b, 0x29, 0x37}};
static const GUID IID_web_IHttpBaseProtocolFilter4 =
    {0x9fe36ccf, 0x2983, 0x4893, {0x94, 0x1f, 0xeb, 0x51, 0x8c, 0xa8, 0xce, 0xf9}};
static const GUID IID_web_IHttpFilter =
    {0xa4cb6dd5, 0x0902, 0x439e, {0xbf, 0xd7, 0xe1, 0x25, 0x52, 0xb1, 0x65, 0xce}};
static const GUID IID_IBuffer_s =
    {0x905a0fe0, 0xbc53, 0x11df, {0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda}};
static const GUID IID_IBufferByteAccess_local =
    {0x905a0fef, 0xbc53, 0x11df, {0x8c, 0x49, 0x00, 0x1e, 0x4f, 0xc6, 0x86, 0xda}};
static const GUID IID_IBufferFactory_s =
    {0x71af914d, 0xc10f, 0x484b, {0xbc, 0x50, 0x14, 0xbc, 0x62, 0x3b, 0x3a, 0x27}};
static const GUID IID_IDataReader_s =
    {0xe2b50029, 0xb4c1, 0x4314, {0xa4, 0xb8, 0xfb, 0x81, 0x3a, 0x2f, 0x27, 0x5e}};
static const GUID IID_IDataReaderFactory_s =
    {0xd7527847, 0x57da, 0x4e15, {0x91, 0x4c, 0x06, 0x80, 0x66, 0x99, 0xa0, 0x98}};
static const GUID IID_IDataReaderStatics_s =
    {0x11fcbefc, 0xfd05, 0x4181, {0x9f, 0x31, 0x65, 0x6e, 0x75, 0x04, 0x92, 0x1e}};
static const GUID IID_IAsyncOpWithProg_HttpResponse_SDK =
    {0x014907a6, 0xaaa3, 0x5546, {0x9b, 0x16, 0x69, 0x51, 0xaf, 0x31, 0x86, 0x17}};

static const GUID header_val_coll_test_iids[] =
{
    { 0xe4f56c1d, 0x5142, 0x4e00, { 0x8e, 0x0f, 0x01, 0x95, 0x09, 0x33, 0x76, 0x29 } },
    { 0x7c0d753e, 0xe899, 0x4378, { 0xb5, 0xc8, 0x41, 0x2d, 0x82, 0x07, 0x11, 0xcc } },
    { 0xf3f44350, 0x581e, 0x4ecc, { 0x9f, 0x59, 0xe5, 0x07, 0xd0, 0x4f, 0x06, 0xe6 } },
    { 0xe78521b3, 0xa0e2, 0x4ac4, { 0x9e, 0x66, 0x79, 0x70, 0x6c, 0xb9, 0xfd, 0x58 } },
    { 0x885d5abd, 0x4b4f, 0x480a, { 0x89, 0xce, 0x8a, 0xed, 0xce, 0xe6, 0xe3, 0xa0 } },
    { 0x3c0c6b73, 0x1342, 0x4587, { 0xa0, 0x56, 0x18, 0xd0, 0x2f, 0xf6, 0x71, 0x65 } },
    { 0x877df74a, 0xd69b, 0x44f8, { 0xad, 0x4f, 0x45, 0x3a, 0xf9, 0xc4, 0x2e, 0xd0 } },
    { 0x202c8c34, 0x2c03, 0x49b8, { 0x96, 0x65, 0x73, 0xe2, 0x7c, 0xb2, 0xfc, 0x79 } },
};

/* Local declarations of the Windows.Web.Http interface surface, following
 * the widl-generated ABI of the Windows SDK metadata. */

typedef struct IHttpContent IHttpContent;
typedef struct IHttpMethod IHttpMethod;
typedef struct IHttpRequestMessage IHttpRequestMessage;
typedef struct IHttpResponseMessage IHttpResponseMessage;
typedef struct IHttpHeaderCollection IHttpHeaderCollection;
typedef struct IHttpClient IHttpClient;
typedef struct IHttpClient2 IHttpClient2;
typedef struct IWebClosable IWebClosable;
typedef struct IWebStringable IWebStringable;
typedef struct IAsyncOpHttp IAsyncOpHttp;

typedef struct IHttpContentVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IHttpContent *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IHttpContent *This);
    ULONG (STDMETHODCALLTYPE *Release)(IHttpContent *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IHttpContent *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IHttpContent *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IHttpContent *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *get_Headers)(IHttpContent *This, IHttpHeaderCollection **value);
    HRESULT (STDMETHODCALLTYPE *BufferAllAsync)(IHttpContent *This, void **op);
    HRESULT (STDMETHODCALLTYPE *ReadAsBufferAsync)(IHttpContent *This, void **op);
    HRESULT (STDMETHODCALLTYPE *ReadAsInputStreamAsync)(IHttpContent *This, void **op);
    HRESULT (STDMETHODCALLTYPE *ReadAsStringAsync)(IHttpContent *This, void **op);
    HRESULT (STDMETHODCALLTYPE *TryComputeLength)(IHttpContent *This, UINT64 *length, boolean *succeeded);
    HRESULT (STDMETHODCALLTYPE *WriteToStreamAsync)(IHttpContent *This, void *stream, void **op);
} IHttpContentVtbl;

struct IHttpContent
{
    const IHttpContentVtbl *lpVtbl;
};

typedef struct IHttpHeaderCollectionVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IHttpHeaderCollection *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IHttpHeaderCollection *This);
    ULONG (STDMETHODCALLTYPE *Release)(IHttpHeaderCollection *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IHttpHeaderCollection *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IHttpHeaderCollection *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IHttpHeaderCollection *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *Append)(IHttpHeaderCollection *This, HSTRING name, HSTRING value);
    HRESULT (STDMETHODCALLTYPE *TryAppendWithoutValidation)(IHttpHeaderCollection *This, HSTRING name, HSTRING value, boolean *succeeded);
} IHttpHeaderCollectionVtbl;

struct IHttpHeaderCollection
{
    const IHttpHeaderCollectionVtbl *lpVtbl;
};

typedef struct IHttpMethodVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IHttpMethod *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IHttpMethod *This);
    ULONG (STDMETHODCALLTYPE *Release)(IHttpMethod *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IHttpMethod *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IHttpMethod *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IHttpMethod *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *get_Method)(IHttpMethod *This, HSTRING *value);
} IHttpMethodVtbl;

struct IHttpMethod
{
    const IHttpMethodVtbl *lpVtbl;
};

typedef struct IHttpRequestMessageVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IHttpRequestMessage *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IHttpRequestMessage *This);
    ULONG (STDMETHODCALLTYPE *Release)(IHttpRequestMessage *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IHttpRequestMessage *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IHttpRequestMessage *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IHttpRequestMessage *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *get_Content)(IHttpRequestMessage *This, IHttpContent **value);
    HRESULT (STDMETHODCALLTYPE *put_Content)(IHttpRequestMessage *This, IHttpContent *value);
    HRESULT (STDMETHODCALLTYPE *get_Headers)(IHttpRequestMessage *This, IHttpHeaderCollection **value);
    HRESULT (STDMETHODCALLTYPE *get_Method)(IHttpRequestMessage *This, IHttpMethod **value);
    HRESULT (STDMETHODCALLTYPE *put_Method)(IHttpRequestMessage *This, IHttpMethod *value);
    HRESULT (STDMETHODCALLTYPE *get_Properties)(IHttpRequestMessage *This, void **value);
    HRESULT (STDMETHODCALLTYPE *get_RequestUri)(IHttpRequestMessage *This, void **value);
    HRESULT (STDMETHODCALLTYPE *put_RequestUri)(IHttpRequestMessage *This, void *value);
    HRESULT (STDMETHODCALLTYPE *get_TransportInformation)(IHttpRequestMessage *This, void **value);
} IHttpRequestMessageVtbl;

struct IHttpRequestMessage
{
    const IHttpRequestMessageVtbl *lpVtbl;
};

typedef struct IHttpResponseMessageVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IHttpResponseMessage *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IHttpResponseMessage *This);
    ULONG (STDMETHODCALLTYPE *Release)(IHttpResponseMessage *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IHttpResponseMessage *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IHttpResponseMessage *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IHttpResponseMessage *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *get_Content)(IHttpResponseMessage *This, IHttpContent **value);
    HRESULT (STDMETHODCALLTYPE *EnsureSuccessStatusCode)(IHttpResponseMessage *This, IHttpResponseMessage **value);
    HRESULT (STDMETHODCALLTYPE *get_Headers)(IHttpResponseMessage *This, IHttpHeaderCollection **value);
    HRESULT (STDMETHODCALLTYPE *get_IsSuccessStatusCode)(IHttpResponseMessage *This, boolean *value);
    HRESULT (STDMETHODCALLTYPE *get_ReasonPhrase)(IHttpResponseMessage *This, HSTRING *value);
    HRESULT (STDMETHODCALLTYPE *put_ReasonPhrase)(IHttpResponseMessage *This, HSTRING value);
    HRESULT (STDMETHODCALLTYPE *get_RequestMessage)(IHttpResponseMessage *This, IHttpRequestMessage **value);
    HRESULT (STDMETHODCALLTYPE *put_RequestMessage)(IHttpResponseMessage *This, IHttpRequestMessage *value);
    HRESULT (STDMETHODCALLTYPE *get_Source)(IHttpResponseMessage *This, INT32 *value);
    HRESULT (STDMETHODCALLTYPE *put_Source)(IHttpResponseMessage *This, INT32 value);
    HRESULT (STDMETHODCALLTYPE *get_StatusCode)(IHttpResponseMessage *This, INT32 *value);
    HRESULT (STDMETHODCALLTYPE *put_StatusCode)(IHttpResponseMessage *This, INT32 value);
    HRESULT (STDMETHODCALLTYPE *get_Version)(IHttpResponseMessage *This, INT32 *value);
    HRESULT (STDMETHODCALLTYPE *put_Version)(IHttpResponseMessage *This, INT32 value);
} IHttpResponseMessageVtbl;

struct IHttpResponseMessage
{
    const IHttpResponseMessageVtbl *lpVtbl;
};

typedef struct IHttpClientVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IHttpClient *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IHttpClient *This);
    ULONG (STDMETHODCALLTYPE *Release)(IHttpClient *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IHttpClient *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IHttpClient *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IHttpClient *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *DeleteAsync)(IHttpClient *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *GetAsync)(IHttpClient *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *GetAsyncCompletionOption)(IHttpClient *This, void *uri, INT32 option, void **op);
    HRESULT (STDMETHODCALLTYPE *GetBufferAsync)(IHttpClient *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *GetInputStreamAsync)(IHttpClient *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *GetStringAsync)(IHttpClient *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *PostAsync)(IHttpClient *This, void *uri, IHttpContent *content, void **op);
    HRESULT (STDMETHODCALLTYPE *PutAsync)(IHttpClient *This, void *uri, IHttpContent *content, void **op);
    HRESULT (STDMETHODCALLTYPE *SendRequestAsync)(IHttpClient *This, IHttpRequestMessage *request, void **op);
    HRESULT (STDMETHODCALLTYPE *SendRequestAsyncCompletionOption)(IHttpClient *This, IHttpRequestMessage *request, INT32 option, void **op);
    HRESULT (STDMETHODCALLTYPE *get_DefaultRequestHeaders)(IHttpClient *This, IHttpHeaderCollection **value);
} IHttpClientVtbl;

struct IHttpClient
{
    const IHttpClientVtbl *lpVtbl;
};

typedef struct IHttpClient2Vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IHttpClient2 *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IHttpClient2 *This);
    ULONG (STDMETHODCALLTYPE *Release)(IHttpClient2 *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IHttpClient2 *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IHttpClient2 *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IHttpClient2 *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *TryDeleteAsync)(IHttpClient2 *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *TryGetAsync)(IHttpClient2 *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *TryGetAsyncCompletionOption)(IHttpClient2 *This, void *uri, INT32 option, void **op);
    HRESULT (STDMETHODCALLTYPE *TryGetBufferAsync)(IHttpClient2 *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *TryGetInputStreamAsync)(IHttpClient2 *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *TryGetStringAsync)(IHttpClient2 *This, void *uri, void **op);
    HRESULT (STDMETHODCALLTYPE *TryPostAsync)(IHttpClient2 *This, void *uri, IHttpContent *content, void **op);
    HRESULT (STDMETHODCALLTYPE *TryPutAsync)(IHttpClient2 *This, void *uri, IHttpContent *content, void **op);
    HRESULT (STDMETHODCALLTYPE *TrySendRequestAsync)(IHttpClient2 *This, IHttpRequestMessage *request, void **op);
    HRESULT (STDMETHODCALLTYPE *TrySendRequestAsyncCompletionOption)(IHttpClient2 *This, IHttpRequestMessage *request, INT32 option, void **op);
} IHttpClient2Vtbl;

struct IHttpClient2
{
    const IHttpClient2Vtbl *lpVtbl;
};

typedef struct IHttpClientFactory IHttpClientFactory;

typedef struct IHttpClientFactoryVtbl
{
    IInspectableVtbl BasedVtbl;
    HRESULT (STDMETHODCALLTYPE *Create)(IHttpClientFactory *This, void *filter, IHttpClient **value);
} IHttpClientFactoryVtbl;

struct IHttpClientFactory
{
    const IHttpClientFactoryVtbl *lpVtbl;
};

typedef struct IHttpRequestMessageFactory IHttpRequestMessageFactory;

typedef struct IHttpRequestMessageFactoryVtbl
{
    IInspectableVtbl BasedVtbl;
    HRESULT (STDMETHODCALLTYPE *Create)(IHttpRequestMessageFactory *This, IHttpMethod *method, void *uri, IHttpRequestMessage **value);
} IHttpRequestMessageFactoryVtbl;

struct IHttpRequestMessageFactory
{
    const IHttpRequestMessageFactoryVtbl *lpVtbl;
};

typedef struct IHttpResponseMessageFactory IHttpResponseMessageFactory;

typedef struct IHttpResponseMessageFactoryVtbl
{
    IInspectableVtbl BasedVtbl;
    HRESULT (STDMETHODCALLTYPE *Create)(IHttpResponseMessageFactory *This, INT32 status_code, IHttpResponseMessage **value);
} IHttpResponseMessageFactoryVtbl;

struct IHttpResponseMessageFactory
{
    const IHttpResponseMessageFactoryVtbl *lpVtbl;
};

typedef struct IHttpStringContentFactory IHttpStringContentFactory;

typedef struct IHttpStringContentFactoryVtbl
{
    IInspectableVtbl BasedVtbl;
    HRESULT (STDMETHODCALLTYPE *CreateFromString)(IHttpStringContentFactory *This, HSTRING content, IHttpContent **value);
    HRESULT (STDMETHODCALLTYPE *CreateFromStringWithEncoding)(IHttpStringContentFactory *This, HSTRING content, INT32 encoding, IHttpContent **value);
    HRESULT (STDMETHODCALLTYPE *CreateFromStringWithEncodingAndMediaType)(IHttpStringContentFactory *This, HSTRING content, INT32 encoding, HSTRING media_type, IHttpContent **value);
} IHttpStringContentFactoryVtbl;

struct IHttpStringContentFactory
{
    const IHttpStringContentFactoryVtbl *lpVtbl;
};

typedef struct IHttpMethodFactory IHttpMethodFactory;

typedef struct IHttpMethodFactoryVtbl
{
    IInspectableVtbl BasedVtbl;
    HRESULT (STDMETHODCALLTYPE *Create)(IHttpMethodFactory *This, HSTRING method, IHttpMethod **value);
} IHttpMethodFactoryVtbl;

struct IHttpMethodFactory
{
    const IHttpMethodFactoryVtbl *lpVtbl;
};

typedef struct IHttpMethodStatics IHttpMethodStatics;

typedef struct IHttpMethodStaticsVtbl
{
    IInspectableVtbl BasedVtbl;
    HRESULT (STDMETHODCALLTYPE *get_Delete)(IHttpMethodStatics *This, IHttpMethod **value);
    HRESULT (STDMETHODCALLTYPE *get_Get)(IHttpMethodStatics *This, IHttpMethod **value);
    HRESULT (STDMETHODCALLTYPE *get_Head)(IHttpMethodStatics *This, IHttpMethod **value);
    HRESULT (STDMETHODCALLTYPE *get_Options)(IHttpMethodStatics *This, IHttpMethod **value);
    HRESULT (STDMETHODCALLTYPE *get_Patch)(IHttpMethodStatics *This, IHttpMethod **value);
    HRESULT (STDMETHODCALLTYPE *get_Post)(IHttpMethodStatics *This, IHttpMethod **value);
    HRESULT (STDMETHODCALLTYPE *get_Put)(IHttpMethodStatics *This, IHttpMethod **value);
} IHttpMethodStaticsVtbl;

struct IHttpMethodStatics
{
    const IHttpMethodStaticsVtbl *lpVtbl;
};

typedef struct IWebClosableVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IWebClosable *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IWebClosable *This);
    ULONG (STDMETHODCALLTYPE *Release)(IWebClosable *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IWebClosable *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IWebClosable *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IWebClosable *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *Close)(IWebClosable *This);
} IWebClosableVtbl;

struct IWebClosable
{
    const IWebClosableVtbl *lpVtbl;
};

typedef struct IWebStringableVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IWebStringable *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IWebStringable *This);
    ULONG (STDMETHODCALLTYPE *Release)(IWebStringable *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IWebStringable *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IWebStringable *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IWebStringable *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *ToString)(IWebStringable *This, HSTRING *value);
} IWebStringableVtbl;

struct IWebStringable
{
    const IWebStringableVtbl *lpVtbl;
};

/* IAsyncOperationWithProgress<HttpResponseMessage, HttpProgress> */
typedef struct IAsyncOpHttpVtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(IAsyncOpHttp *This, REFIID iid, void **out);
    ULONG (STDMETHODCALLTYPE *AddRef)(IAsyncOpHttp *This);
    ULONG (STDMETHODCALLTYPE *Release)(IAsyncOpHttp *This);
    HRESULT (STDMETHODCALLTYPE *GetIids)(IAsyncOpHttp *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(IAsyncOpHttp *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(IAsyncOpHttp *This, TrustLevel *level);
    HRESULT (STDMETHODCALLTYPE *put_Progress)(IAsyncOpHttp *This, void *handler);
    HRESULT (STDMETHODCALLTYPE *get_Progress)(IAsyncOpHttp *This, void **handler);
    HRESULT (STDMETHODCALLTYPE *put_Completed)(IAsyncOpHttp *This, void *handler);
    HRESULT (STDMETHODCALLTYPE *get_Completed)(IAsyncOpHttp *This, void **handler);
    HRESULT (STDMETHODCALLTYPE *GetResults)(IAsyncOpHttp *This, void *results);
} IAsyncOpHttpVtbl;
/* COBJMACROS-style call macros for the locally declared interfaces. */

#define IHttpContent_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IHttpContent_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IHttpContent_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IHttpContent_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IHttpContent_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IHttpContent_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IHttpContent_BufferAllAsync(This,...) (This)->lpVtbl->BufferAllAsync(This, ##__VA_ARGS__)
#define IHttpContent_ReadAsBufferAsync(This,...) (This)->lpVtbl->ReadAsBufferAsync(This, ##__VA_ARGS__)
#define IHttpContent_ReadAsInputStreamAsync(This,...) (This)->lpVtbl->ReadAsInputStreamAsync(This, ##__VA_ARGS__)
#define IHttpContent_ReadAsStringAsync(This,...) (This)->lpVtbl->ReadAsStringAsync(This, ##__VA_ARGS__)
#define IHttpContent_TryComputeLength(This,...) (This)->lpVtbl->TryComputeLength(This, ##__VA_ARGS__)
#define IHttpContent_WriteToStreamAsync(This,...) (This)->lpVtbl->WriteToStreamAsync(This, ##__VA_ARGS__)
#define IHttpContent_get_Headers(This,...) (This)->lpVtbl->get_Headers(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_Append(This,...) (This)->lpVtbl->Append(This, ##__VA_ARGS__)
#define IHttpHeaderCollection_TryAppendWithoutValidation(This,...) (This)->lpVtbl->TryAppendWithoutValidation(This, ##__VA_ARGS__)
#define IHttpMethod_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IHttpMethod_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IHttpMethod_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IHttpMethod_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IHttpMethod_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IHttpMethod_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IHttpMethod_get_Method(This,...) (This)->lpVtbl->get_Method(This, ##__VA_ARGS__)
#define IHttpRequestMessage_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IHttpRequestMessage_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IHttpRequestMessage_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IHttpRequestMessage_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IHttpRequestMessage_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IHttpRequestMessage_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IHttpRequestMessage_get_Content(This,...) (This)->lpVtbl->get_Content(This, ##__VA_ARGS__)
#define IHttpRequestMessage_put_Content(This,...) (This)->lpVtbl->put_Content(This, ##__VA_ARGS__)
#define IHttpRequestMessage_get_Headers(This,...) (This)->lpVtbl->get_Headers(This, ##__VA_ARGS__)
#define IHttpRequestMessage_get_Method(This,...) (This)->lpVtbl->get_Method(This, ##__VA_ARGS__)
#define IHttpRequestMessage_put_Method(This,...) (This)->lpVtbl->put_Method(This, ##__VA_ARGS__)
#define IHttpRequestMessage_get_Properties(This,...) (This)->lpVtbl->get_Properties(This, ##__VA_ARGS__)
#define IHttpRequestMessage_get_RequestUri(This,...) (This)->lpVtbl->get_RequestUri(This, ##__VA_ARGS__)
#define IHttpRequestMessage_put_RequestUri(This,...) (This)->lpVtbl->put_RequestUri(This, ##__VA_ARGS__)
#define IHttpRequestMessage_get_TransportInformation(This,...) (This)->lpVtbl->get_TransportInformation(This, ##__VA_ARGS__)
#define IHttpResponseMessage_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IHttpResponseMessage_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IHttpResponseMessage_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IHttpResponseMessage_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IHttpResponseMessage_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IHttpResponseMessage_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IHttpResponseMessage_EnsureSuccessStatusCode(This,...) (This)->lpVtbl->EnsureSuccessStatusCode(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_Content(This,...) (This)->lpVtbl->get_Content(This, ##__VA_ARGS__)
#define IHttpResponseMessage_put_Content(This,...) (This)->lpVtbl->put_Content(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_Headers(This,...) (This)->lpVtbl->get_Headers(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_IsSuccessStatusCode(This,...) (This)->lpVtbl->get_IsSuccessStatusCode(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_ReasonPhrase(This,...) (This)->lpVtbl->get_ReasonPhrase(This, ##__VA_ARGS__)
#define IHttpResponseMessage_put_ReasonPhrase(This,...) (This)->lpVtbl->put_ReasonPhrase(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_RequestMessage(This,...) (This)->lpVtbl->get_RequestMessage(This, ##__VA_ARGS__)
#define IHttpResponseMessage_put_RequestMessage(This,...) (This)->lpVtbl->put_RequestMessage(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_Source(This,...) (This)->lpVtbl->get_Source(This, ##__VA_ARGS__)
#define IHttpResponseMessage_put_Source(This,...) (This)->lpVtbl->put_Source(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_StatusCode(This,...) (This)->lpVtbl->get_StatusCode(This, ##__VA_ARGS__)
#define IHttpResponseMessage_put_StatusCode(This,...) (This)->lpVtbl->put_StatusCode(This, ##__VA_ARGS__)
#define IHttpResponseMessage_get_Version(This,...) (This)->lpVtbl->get_Version(This, ##__VA_ARGS__)
#define IHttpResponseMessage_put_Version(This,...) (This)->lpVtbl->put_Version(This, ##__VA_ARGS__)
#define IHttpClient_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IHttpClient_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IHttpClient_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IHttpClient_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IHttpClient_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IHttpClient_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IHttpClient_DeleteAsync(This,...) (This)->lpVtbl->DeleteAsync(This, ##__VA_ARGS__)
#define IHttpClient_GetAsync(This,...) (This)->lpVtbl->GetAsync(This, ##__VA_ARGS__)
#define IHttpClient_GetAsyncCompletionOption(This,...) (This)->lpVtbl->GetAsyncCompletionOption(This, ##__VA_ARGS__)
#define IHttpClient_GetBufferAsync(This,...) (This)->lpVtbl->GetBufferAsync(This, ##__VA_ARGS__)
#define IHttpClient_GetInputStreamAsync(This,...) (This)->lpVtbl->GetInputStreamAsync(This, ##__VA_ARGS__)
#define IHttpClient_GetStringAsync(This,...) (This)->lpVtbl->GetStringAsync(This, ##__VA_ARGS__)
#define IHttpClient_PostAsync(This,...) (This)->lpVtbl->PostAsync(This, ##__VA_ARGS__)
#define IHttpClient_PutAsync(This,...) (This)->lpVtbl->PutAsync(This, ##__VA_ARGS__)
#define IHttpClient_SendRequestAsync(This,...) (This)->lpVtbl->SendRequestAsync(This, ##__VA_ARGS__)
#define IHttpClient_SendRequestAsyncCompletionOption(This,...) (This)->lpVtbl->SendRequestAsyncCompletionOption(This, ##__VA_ARGS__)
#define IHttpClient_get_DefaultRequestHeaders(This,...) (This)->lpVtbl->get_DefaultRequestHeaders(This, ##__VA_ARGS__)
#define IHttpClient2_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IHttpClient2_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IHttpClient2_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IHttpClient2_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IHttpClient2_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IHttpClient2_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IHttpClient2_TryDeleteAsync(This,...) (This)->lpVtbl->TryDeleteAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TryGetAsync(This,...) (This)->lpVtbl->TryGetAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TryGetAsyncCompletionOption(This,...) (This)->lpVtbl->TryGetAsyncCompletionOption(This, ##__VA_ARGS__)
#define IHttpClient2_TryGetBufferAsync(This,...) (This)->lpVtbl->TryGetBufferAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TryGetInputStreamAsync(This,...) (This)->lpVtbl->TryGetInputStreamAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TryGetStringAsync(This,...) (This)->lpVtbl->TryGetStringAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TryPostAsync(This,...) (This)->lpVtbl->TryPostAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TryPutAsync(This,...) (This)->lpVtbl->TryPutAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TrySendRequestAsync(This,...) (This)->lpVtbl->TrySendRequestAsync(This, ##__VA_ARGS__)
#define IHttpClient2_TrySendRequestAsyncCompletionOption(This,...) (This)->lpVtbl->TrySendRequestAsyncCompletionOption(This, ##__VA_ARGS__)
#define IHttpClientFactory_Create(This,...) (This)->lpVtbl->Create(This, ##__VA_ARGS__)
#define IHttpRequestMessageFactory_Create(This,...) (This)->lpVtbl->Create(This, ##__VA_ARGS__)
#define IHttpResponseMessageFactory_Create(This,...) (This)->lpVtbl->Create(This, ##__VA_ARGS__)
#define IHttpStringContentFactory_CreateFromString(This,...) (This)->lpVtbl->CreateFromString(This, ##__VA_ARGS__)
#define IHttpStringContentFactory_CreateFromStringWithEncoding(This,...) (This)->lpVtbl->CreateFromStringWithEncoding(This, ##__VA_ARGS__)
#define IHttpStringContentFactory_CreateFromStringWithEncodingAndMediaType(This,...) (This)->lpVtbl->CreateFromStringWithEncodingAndMediaType(This, ##__VA_ARGS__)
#define IHttpMethodFactory_Create(This,...) (This)->lpVtbl->Create(This, ##__VA_ARGS__)
#define IHttpMethodStatics_get_Delete(This,...) (This)->lpVtbl->get_Delete(This, ##__VA_ARGS__)
#define IHttpMethodStatics_get_Get(This,...) (This)->lpVtbl->get_Get(This, ##__VA_ARGS__)
#define IHttpMethodStatics_get_Head(This,...) (This)->lpVtbl->get_Head(This, ##__VA_ARGS__)
#define IHttpMethodStatics_get_Options(This,...) (This)->lpVtbl->get_Options(This, ##__VA_ARGS__)
#define IHttpMethodStatics_get_Patch(This,...) (This)->lpVtbl->get_Patch(This, ##__VA_ARGS__)
#define IHttpMethodStatics_get_Post(This,...) (This)->lpVtbl->get_Post(This, ##__VA_ARGS__)
#define IHttpMethodStatics_get_Put(This,...) (This)->lpVtbl->get_Put(This, ##__VA_ARGS__)
#define IWebClosable_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IWebClosable_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IWebClosable_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IWebClosable_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IWebClosable_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IWebClosable_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IWebClosable_Close(This,...) (This)->lpVtbl->Close(This, ##__VA_ARGS__)
#define IWebStringable_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IWebStringable_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IWebStringable_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IWebStringable_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IWebStringable_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IWebStringable_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IWebStringable_ToString(This,...) (This)->lpVtbl->ToString(This, ##__VA_ARGS__)
#define IAsyncOpHttp_QueryInterface(This,...) (This)->lpVtbl->QueryInterface(This, ##__VA_ARGS__)
#define IAsyncOpHttp_AddRef(This,...) (This)->lpVtbl->AddRef(This, ##__VA_ARGS__)
#define IAsyncOpHttp_Release(This,...) (This)->lpVtbl->Release(This, ##__VA_ARGS__)
#define IAsyncOpHttp_GetIids(This,...) (This)->lpVtbl->GetIids(This, ##__VA_ARGS__)
#define IAsyncOpHttp_GetRuntimeClassName(This,...) (This)->lpVtbl->GetRuntimeClassName(This, ##__VA_ARGS__)
#define IAsyncOpHttp_GetTrustLevel(This,...) (This)->lpVtbl->GetTrustLevel(This, ##__VA_ARGS__)
#define IAsyncOpHttp_put_Progress(This,...) (This)->lpVtbl->put_Progress(This, ##__VA_ARGS__)
#define IAsyncOpHttp_get_Progress(This,...) (This)->lpVtbl->get_Progress(This, ##__VA_ARGS__)
#define IAsyncOpHttp_put_Completed(This,...) (This)->lpVtbl->put_Completed(This, ##__VA_ARGS__)
#define IAsyncOpHttp_get_Completed(This,...) (This)->lpVtbl->get_Completed(This, ##__VA_ARGS__)
#define IAsyncOpHttp_GetResults(This,...) (This)->lpVtbl->GetResults(This, ##__VA_ARGS__)


struct IAsyncOpHttp
{
    const IAsyncOpHttpVtbl *lpVtbl;
};

struct async_completed_handler
{
    const struct async_completed_handler_vtbl *lpVtbl;
    BOOL invoked;
    void *async;
    int status;
};

static HRESULT WINAPI async_completed_handler_QueryInterface( struct async_completed_handler *This, REFIID iid, void **out )
{
    if (IsEqualGUID( iid, &IID_IUnknown ) || IsEqualGUID( iid, &IID_IAgileObject ))
    {
        *out = This;
        return S_OK;
    }
    *out = NULL;
    return E_NOINTERFACE;
}
static ULONG WINAPI async_completed_handler_AddRef( struct async_completed_handler *This ) { return 2; }
static ULONG WINAPI async_completed_handler_Release( struct async_completed_handler *This ) { return 1; }
static HRESULT WINAPI async_completed_handler_Invoke( struct async_completed_handler *This, void *async, int status )
{
    This->invoked = TRUE;
    This->async = async;
    This->status = status;
    return S_OK;
}

static const struct async_completed_handler_vtbl
{
    HRESULT (STDMETHODCALLTYPE *QueryInterface)( struct async_completed_handler *This, REFIID iid, void **out );
    ULONG (STDMETHODCALLTYPE *AddRef)( struct async_completed_handler *This );
    ULONG (STDMETHODCALLTYPE *Release)( struct async_completed_handler *This );
    HRESULT (STDMETHODCALLTYPE *Invoke)( struct async_completed_handler *This, void *async, int status );
} async_completed_handler_vtbl =
{
    async_completed_handler_QueryInterface,
    async_completed_handler_AddRef,
    async_completed_handler_Release,
    async_completed_handler_Invoke,
};

static void check_http_string( unsigned int line, HSTRING str, const WCHAR *expected )
{
    const WCHAR *buffer = WindowsGetStringRawBuffer( str, NULL );
    ok_(__FILE__, line)( !wcscmp( buffer, expected ), "got string %s, expected %s.\n", debugstr_w(buffer), debugstr_w(expected) );
}

#define check_string( str, expected ) check_http_string( __LINE__, str, expected )

static void check_runtimeclass_str( unsigned int line, IInspectable *inspectable, const WCHAR *class_name )
{
    HSTRING str;
    HRESULT hr;

    hr = IInspectable_GetRuntimeClassName( inspectable, &str );
    ok_(__FILE__, line)( hr == S_OK, "got hr %#lx.\n", hr );
    check_http_string( __LINE__, str, class_name );
    WindowsDeleteString( str );
}

static void check_nointerface( void *obj, const GUID *iid )
{
    IInspectable *iface = obj;
    IInspectable *inspectable;
    HRESULT hr;

    inspectable = (void *)0xdeadbeef;
    hr = IInspectable_QueryInterface( iface, iid, (void **)&inspectable );
    ok( hr == E_NOINTERFACE, "got hr %#lx.\n", hr );
    ok( inspectable == NULL, "got interface %p.\n", inspectable );
}

static void get_factory( const WCHAR *class_name, IActivationFactory **factory )
{
    HSTRING str;
    HRESULT hr;

    hr = WindowsCreateString( class_name, wcslen( class_name ), &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoGetActivationFactory( str, &IID_IActivationFactory, (void **)factory );
    WindowsDeleteString( str );
    ok( hr == S_OK || broken( hr == REGDB_E_CLASSNOTREG ), "got hr %#lx.\n", hr );
    if (hr != S_OK) *factory = NULL;
}

static void test_HttpClientFactory(void)
{
    static const struct
    {
        const WCHAR *class_name;
        const GUID *factory_iid;
    }
    classes[] =
    {
        { L"Windows.Web.Http.HttpClient", &IID_IHttpClientFactory },
        { L"Windows.Web.Http.HttpRequestMessage", &IID_IHttpRequestMessageFactory },
        { L"Windows.Web.Http.HttpResponseMessage", &IID_IHttpResponseMessageFactory },
        { L"Windows.Web.Http.HttpStringContent", &IID_IHttpStringContentFactory },
        { L"Windows.Web.Http.HttpMethod", &IID_IHttpMethodFactory },
    };
    unsigned int i;

    for (i = 0; i < ARRAY_SIZE( classes ); i++)
    {
        IInspectable *inspectable = (void *)0xdeadbeef;
        IActivationFactory *factory;
        HSTRING str;
        HRESULT hr;
        LONG ref;

        get_factory( classes[i].class_name, &factory );
        if (!factory)
        {
            win_skip( "%s runtimeclass not registered, skipping tests.\n", wine_dbgstr_w( classes[i].class_name ) );
            continue;
        }

        check_interface( factory, &IID_IUnknown );
        check_interface( factory, &IID_IInspectable );
        check_interface( factory, &IID_IAgileObject );
        check_interface( factory, &IID_IActivationFactory );

        /* The activation factory must not expose instance interfaces. */
        check_nointerface( factory, &IID_IHttpClient );

        hr = IActivationFactory_QueryInterface( factory, classes[i].factory_iid, (void **)&inspectable );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        if (SUCCEEDED(hr)) IInspectable_Release( inspectable );

        hr = WindowsCreateString( classes[i].class_name, wcslen( classes[i].class_name ), &str );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        hr = RoActivateInstance( str, &inspectable );
        WindowsDeleteString( str );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        if (hr == S_OK)
        {
            check_runtimeclass_str( __LINE__, inspectable, classes[i].class_name );
            check_interface( inspectable, &IID_IAgileObject );
            IInspectable_Release( inspectable );
        }

        ref = IActivationFactory_Release( factory );
        ok( ref == 1, "got ref %ld.\n", ref );
    }
}

static void test_HttpRequestMessage(void)
{
    IHttpRequestMessageFactory *req_factory = (void *)0xdeadbeef;
    IHttpStringContentFactory *str_factory = (void *)0xdeadbeef;
    IHttpHeaderCollection *headers = (void *)0xdeadbeef;
    IHttpRequestMessage *request = (void *)0xdeadbeef;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IHttpContent *content = (void *)0xdeadbeef;
    IWebStringable *stringable = (void *)0xdeadbeef;
    IHttpMethod *method = (void *)0xdeadbeef;
    IWebClosable *closable = (void *)0xdeadbeef;
    IInspectable *inspectable = (void *)0xdeadbeef;
    boolean succeeded;
    UINT64 length;
    HSTRING str, str2;
    HRESULT hr;
    LONG ref;

    get_factory( L"Windows.Web.Http.HttpRequestMessage", &factory );
    if (!factory)
    {
        win_skip( "Windows.Web.Http.HttpRequestMessage runtimeclass not registered, skipping tests.\n" );
        return;
    }
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpRequestMessageFactory, (void **)&req_factory );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IActivationFactory_Release( factory );

    get_factory( L"Windows.Web.Http.HttpStringContent", &factory );
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpStringContentFactory, (void **)&str_factory );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IActivationFactory_Release( factory );

    /* RoActivateInstance default-constructs the request */
    hr = WindowsCreateString( L"Windows.Web.Http.HttpRequestMessage", 35, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = RoActivateInstance( str, &inspectable );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_runtimeclass_str( __LINE__, inspectable, L"Windows.Web.Http.HttpRequestMessage" );
    check_interface( inspectable, &IID_IHttpRequestMessage );
    check_interface( inspectable, &IID_web_IClosable );
    check_nointerface( inspectable, &IID_IHttpResponseMessage );

    hr = IInspectable_QueryInterface( inspectable, &IID_IHttpRequestMessage, (void **)&request );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IInspectable_Release( inspectable );

    /* Method defaults to GET */
    hr = IHttpRequestMessage_get_Method( request, &method );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( method, &IID_IHttpMethod );
    check_interface( method, &IID_IStringable_local );
    hr = IHttpMethod_get_Method( method, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"GET" );
    WindowsDeleteString( str );
    IHttpMethod_Release( method );

    /* Content roundtrip */
    hr = IHttpRequestMessage_get_Content( request, &content );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( content == NULL, "got content %p.\n", content );

    hr = WindowsCreateString( L"Hello Wine", 10, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpStringContentFactory_CreateFromString( str_factory, str, &content );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( content, &IID_IHttpContent );
    check_interface( content, &IID_web_IClosable );
    check_interface( content, &IID_IStringable_local );
    check_runtimeclass_str( __LINE__, (IInspectable *)content, L"Windows.Web.Http.HttpStringContent" );

    hr = IHttpRequestMessage_put_Content( request, content );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    content = NULL;
    hr = IHttpRequestMessage_get_Content( request, &content );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( content != NULL, "got content %p.\n", content );
    IHttpContent_Release( content ); /* get ref */
    IHttpContent_Release( content ); /* create ref, request holds its own */

    /* Content string manipulation */
    hr = WindowsCreateString( L"Test", 4, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpStringContentFactory_CreateFromString( str_factory, str, &content );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpContent_QueryInterface( content, &IID_IStringable_local, (void **)&stringable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IWebStringable_ToString( stringable, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"Test" );
    WindowsDeleteString( str );
    IWebStringable_Release( stringable );

    length = 0;
    succeeded = FALSE;
    hr = IHttpContent_TryComputeLength( content, &length, &succeeded );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( succeeded, "compute length failed.\n" );
    ok( length == 4, "got length %s.\n", wine_dbgstr_longlong( length ) ); /* UTF-8 encoding, as on Windows */

    /* ReadAsStringAsync returns the content string through the async operation */
    hr = IHttpContent_ReadAsStringAsync( content, (void **)&inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr) && inspectable)
    {
        IAsyncOpHttp *op = (IAsyncOpHttp *)inspectable;
        HSTRING result = NULL;

        hr = IAsyncOpHttp_GetResults( op, (void **)&result );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        if (SUCCEEDED(hr))
        {
            check_string( result, L"Test" );
            WindowsDeleteString( result );
        }
        ref = IAsyncOpHttp_Release( op );
        ok( ref == 0, "got ref %ld.\n", ref );
    }

    /* Content headers */
    hr = IHttpContent_get_Headers( content, &headers );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( headers, &IID_IHttpContentHeaderCollection );
    hr = WindowsCreateString( L"Content-Type", 12, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCreateString( L"text/plain", 10, &str2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpHeaderCollection_Append( headers, str, str2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    succeeded = FALSE;
    hr = IHttpHeaderCollection_TryAppendWithoutValidation( headers, str, str2, &succeeded );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( succeeded, "TryAppendWithoutValidation failed.\n" );
    WindowsDeleteString( str );
    WindowsDeleteString( str2 );
    IHttpHeaderCollection_Release( headers );

    hr = IHttpContent_QueryInterface( content, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IWebClosable_Close( closable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IWebClosable_Release( closable );
    IHttpContent_Release( content );

    /* Request headers */
    hr = IHttpRequestMessage_get_Headers( request, &headers );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( headers, &IID_IHttpRequestHeaderCollection );
    check_nointerface( headers, &IID_IHttpResponseHeaderCollection );
    IHttpHeaderCollection_Release( headers );

    /* Properties and Uri accessors are reachable */
    hr = IHttpRequestMessage_get_Properties( request, (void **)&inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (inspectable) IInspectable_Release( inspectable );

    inspectable = (void *)0xdeadbeef;
    hr = IHttpRequestMessage_get_RequestUri( request, (void **)&inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( inspectable == NULL, "got uri %p.\n", inspectable );
    hr = IHttpRequestMessage_put_RequestUri( request, NULL );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    /* put_Method with a custom verb */
    get_factory( L"Windows.Web.Http.HttpMethod", &factory );
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpMethodFactory, (void **)&inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = WindowsCreateString( L"CUSTOM", 6, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpMethodFactory_Create( (IHttpMethodFactory *)inspectable, str, &method );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IInspectable_Release( inspectable );
    IActivationFactory_Release( factory );

    hr = IHttpRequestMessage_put_Method( request, method );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpRequestMessage_get_Method( request, &method );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpMethod_get_Method( method, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"CUSTOM" );
    WindowsDeleteString( str );
    IHttpMethod_Release( method ); /* get ref */
    IHttpMethod_Release( method ); /* create ref, request holds its own */

    ref = IHttpRequestMessage_Release( request );
    ok( ref == 0, "got ref %ld.\n", ref );

    /* Factory Create path */
    hr = IHttpRequestMessageFactory_Create( req_factory, NULL, NULL, &request );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
    {
        check_runtimeclass_str( __LINE__, (IInspectable *)request, L"Windows.Web.Http.HttpRequestMessage" );
        ref = IHttpRequestMessage_Release( request );
        ok( ref == 0, "got ref %ld.\n", ref );
    }

    ref = IActivationFactory_Release( (IActivationFactory *)req_factory );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( (IActivationFactory *)str_factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_HttpResponseMessage(void)
{
    IHttpResponseMessageFactory *resp_factory = (void *)0xdeadbeef;
    IHttpHeaderCollection *headers = (void *)0xdeadbeef;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IHttpContent *content = (void *)0xdeadbeef;
    IWebClosable *closable = (void *)0xdeadbeef;
    IHttpResponseMessage *self = (void *)0xdeadbeef;
    IHttpResponseMessage *resp = (void *)0xdeadbeef;
    IHttpRequestMessage *request = (void *)0xdeadbeef;
    boolean success;
    INT32 value;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    get_factory( L"Windows.Web.Http.HttpResponseMessage", &factory );
    if (!factory)
    {
        win_skip( "Windows.Web.Http.HttpResponseMessage runtimeclass not registered, skipping tests.\n" );
        return;
    }
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpResponseMessageFactory, (void **)&resp_factory );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IHttpResponseMessageFactory_Create( resp_factory, 404 /* NotFound */, &resp );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_runtimeclass_str( __LINE__, (IInspectable *)resp, L"Windows.Web.Http.HttpResponseMessage" );
    check_interface( resp, &IID_IHttpResponseMessage );
    check_interface( resp, &IID_web_IClosable );

    value = 0;
    hr = IHttpResponseMessage_get_StatusCode( resp, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == 404, "got status code %d.\n", value );

    success = TRUE;
    hr = IHttpResponseMessage_get_IsSuccessStatusCode( resp, &success );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( !success, "got success %u.\n", success );

    self = (void *)0xdeadbeef;
    hr = IHttpResponseMessage_EnsureSuccessStatusCode( resp, &self );
    ok( hr == E_FAIL, "got hr %#lx.\n", hr );

    hr = IHttpResponseMessage_put_StatusCode( resp, 200 /* Ok */ );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    success = FALSE;
    hr = IHttpResponseMessage_get_IsSuccessStatusCode( resp, &success );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( success, "got success %u.\n", success );
    self = NULL;
    hr = IHttpResponseMessage_EnsureSuccessStatusCode( resp, &self );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( self == resp, "got response %p.\n", self );
    if (SUCCEEDED(hr) && self) IHttpResponseMessage_Release( self );

    hr = IHttpResponseMessage_get_ReasonPhrase( resp, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"OK" );
    WindowsDeleteString( str );
    hr = WindowsCreateString( L"Custom Reason", 13, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpResponseMessage_put_ReasonPhrase( resp, str );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpResponseMessage_get_ReasonPhrase( resp, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"Custom Reason" );
    WindowsDeleteString( str );

    hr = IHttpResponseMessage_get_Content( resp, &content );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( content != NULL, "got content %p.\n", content );
    check_interface( content, &IID_IHttpContent );
    {
        IWebStringable *content_str = NULL;
        hr = IHttpContent_QueryInterface( content, &IID_IStringable_local, (void **)&content_str );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        if (content_str)
        {
            hr = IWebStringable_ToString( content_str, &str );
            ok( hr == S_OK, "got hr %#lx.\n", hr );
            check_string( str, L"<html><head><title>Response</title></head><body></body></html>" );
            WindowsDeleteString( str );
            IWebStringable_Release( content_str );
        }
    }
    IHttpContent_Release( content );

    hr = IHttpResponseMessage_get_Headers( resp, &headers );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( headers, &IID_IHttpResponseHeaderCollection );
    check_nointerface( headers, &IID_IHttpRequestHeaderCollection );
    IHttpHeaderCollection_Release( headers );

    value = 0xdeadbeef;
    hr = IHttpResponseMessage_get_Source( resp, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == 2 /* HttpResponseMessageSource Network */, "got source %d.\n", value );
    value = 0xdeadbeef;
    hr = IHttpResponseMessage_get_Version( resp, &value );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( value == 1 /* Http11 */, "got version %d.\n", value );

    request = (void *)0xdeadbeef;
    hr = IHttpResponseMessage_get_RequestMessage( resp, &request );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( request == NULL, "got request %p.\n", request );

    hr = IHttpResponseMessage_QueryInterface( resp, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IWebClosable_Close( closable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ref = IWebClosable_Release( closable );
    ok( ref == 1, "got ref %ld.\n", ref );

    ref = IHttpResponseMessage_Release( resp );
    ok( ref == 0, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( (IActivationFactory *)resp_factory );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_HttpClient(void)
{
    static const WCHAR *async_op_class =
        L"Windows.Foundation.IAsyncOperationWithProgress`2<Windows.Web.Http.HttpResponseMessage, Windows.Web.Http.HttpProgress>";
    IHttpRequestMessageFactory *req_factory = (void *)0xdeadbeef;
    IHttpStringContentFactory *str_factory = (void *)0xdeadbeef;
    IHttpHeaderCollection *headers = (void *)0xdeadbeef;
    IActivationFactory *str_f = (void *)0xdeadbeef;
    IActivationFactory *req_f = (void *)0xdeadbeef;
    struct async_completed_handler handler;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IHttpResponseMessage *resp = (void *)0xdeadbeef;
    IHttpClient2 *client2 = (void *)0xdeadbeef;
    IHttpRequestMessage *request = (void *)0xdeadbeef;
    IAsyncOpHttp *op = (void *)0xdeadbeef;
    IHttpContent *content = (void *)0xdeadbeef;
    IWebClosable *closable = (void *)0xdeadbeef;
    IInspectable *inspectable = (void *)0xdeadbeef;
    IHttpClient *client = (void *)0xdeadbeef;
    IAsyncInfo *info = (void *)0xdeadbeef;
    AsyncStatus status;
    HSTRING str;
    HRESULT hr, error;
    INT32 code;
    UINT32 id;
    LONG ref;

    get_factory( L"Windows.Web.Http.HttpClient", &factory );
    if (!factory)
    {
        win_skip( "Windows.Web.Http.HttpClient runtimeclass not registered, skipping tests.\n" );
        return;
    }
    get_factory( L"Windows.Web.Http.HttpRequestMessage", &req_f );
    hr = IActivationFactory_QueryInterface( req_f, &IID_IHttpRequestMessageFactory, (void **)&req_factory );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IActivationFactory_Release( req_f );
    get_factory( L"Windows.Web.Http.HttpStringContent", &str_f );
    hr = IActivationFactory_QueryInterface( str_f, &IID_IHttpStringContentFactory, (void **)&str_factory );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IActivationFactory_Release( str_f );

    /* Factory Create produces an IHttpClient */
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpClientFactory, (void **)&inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpClientFactory_Create( (IHttpClientFactory *)inspectable, NULL, &client );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IInspectable_Release( inspectable );

    check_runtimeclass_str( __LINE__, (IInspectable *)client, L"Windows.Web.Http.HttpClient" );
    check_interface( client, &IID_IHttpClient );
    check_interface( client, &IID_IHttpClient2 );
    check_interface( client, &IID_web_IClosable );
    check_nointerface( client, &IID_IReferenceTracker_wine );

    hr = IHttpClient_QueryInterface( client, &IID_IHttpClient2, (void **)&client2 );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    /* Default request headers */
    hr = IHttpClient_get_DefaultRequestHeaders( client, &headers );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( headers, &IID_IHttpRequestHeaderCollection );
    hr = WindowsCreateString( L"User-Agent", 10, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpHeaderCollection_Append( headers, str, str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    WindowsDeleteString( str );
    IHttpHeaderCollection_Release( headers );

    /* GetAsync returns IAsyncOperationWithProgress<HttpResponseMessage, HttpProgress> */
    hr = IHttpClient_GetAsync( client, NULL, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( op, &IID_IAsyncOperationWithProgress_HttpResponseMessage_HttpProgress );
    check_interface( op, &IID_IAsyncInfo );
    check_nointerface( op, &IID_IReferenceTracker_wine );
    check_runtimeclass_str( __LINE__, (IInspectable *)op, async_op_class );

    hr = IAsyncOpHttp_QueryInterface( op, &IID_IAsyncInfo, (void **)&info );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    status = (AsyncStatus)0xdeadbeef;
    hr = IAsyncInfo_get_Status( info, &status );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( status == Started || status == Completed, "got status %u.\n", status );

    id = 0;
    hr = IAsyncInfo_get_Id( info, &id );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( id != 0, "got id %u.\n", id );

    error = 0xdeadbeef;
    hr = IAsyncInfo_get_ErrorCode( info, &error );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( error == S_OK, "got error %#lx.\n", error );

    /* Completed handler is invoked synchronously for completed operations */
    handler.invoked = FALSE;
    handler.async = NULL;
    handler.status = -1;
    handler.lpVtbl = &async_completed_handler_vtbl;
    hr = IAsyncOpHttp_put_Completed( op, &handler );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( handler.invoked, "handler not invoked.\n" );
    ok( handler.async == op, "got async %p.\n", handler.async );
    ok( handler.status == Completed, "got status %d.\n", handler.status );
    inspectable = (void *)0xdeadbeef;
    hr = IAsyncOpHttp_get_Completed( op, (void **)&inspectable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( inspectable == NULL, "got handler %p.\n", inspectable );

    /* GetResults returns the HttpResponseMessage */
    resp = (void *)0xdeadbeef;
    hr = IAsyncOpHttp_GetResults( op, &resp );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( resp != NULL, "got response %p.\n", resp );
    if (resp)
    {
        check_interface( resp, &IID_IHttpResponseMessage );
        code = 0;
        hr = IHttpResponseMessage_get_StatusCode( resp, &code );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( code == 200, "got status code %d.\n", code );
        IHttpResponseMessage_Release( resp );
    }

    hr = IAsyncInfo_Cancel( info );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IAsyncInfo_Close( info );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IAsyncInfo_Release( info );
    ref = IAsyncOpHttp_Release( op );
    ok( ref == 0, "got ref %ld.\n", ref );

    /* PostAsync with string content */
    hr = WindowsCreateString( L"payload", 7, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpStringContentFactory_CreateFromString( str_factory, str, &content );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    hr = IHttpClient_PostAsync( client, NULL, content, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    resp = NULL;
    hr = IAsyncOpHttp_GetResults( op, &resp );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( resp != NULL, "got response %p.\n", resp );
    if (resp) IHttpResponseMessage_Release( resp );
    IAsyncOpHttp_Release( op );

    hr = IHttpClient_PutAsync( client, NULL, content, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IAsyncOpHttp_Release( op );
    hr = IHttpClient_DeleteAsync( client, NULL, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IAsyncOpHttp_Release( op );

    /* SendRequestAsync with an explicit request message */
    hr = IHttpRequestMessageFactory_Create( req_factory, NULL, NULL, &request );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpClient_SendRequestAsync( client, request, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    resp = NULL;
    hr = IAsyncOpHttp_GetResults( op, &resp );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ok( resp != NULL, "got response %p.\n", resp );
    if (resp)
    {
        IHttpContent *resp_content = NULL;

        code = 0;
        hr = IHttpResponseMessage_get_StatusCode( resp, &code );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( code == 200, "got status code %d.\n", code );

        hr = IHttpResponseMessage_get_Content( resp, &resp_content );
        ok( hr == S_OK, "got hr %#lx.\n", hr );
        ok( resp_content != NULL, "got content %p.\n", resp_content );
        if (resp_content)
        {
            check_interface( resp_content, &IID_IHttpContent );
            IHttpContent_Release( resp_content );
        }
        IHttpResponseMessage_Release( resp );
    }
    IAsyncOpHttp_Release( op );
    IHttpRequestMessage_Release( request );

    /* GetStringAsync returns an empty string operation */
    hr = IHttpClient_GetStringAsync( client, NULL, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    str = (void *)0xdeadbeef;
    hr = IAsyncOpHttp_GetResults( op, (void **)&str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (SUCCEEDED(hr))
    {
        check_string( str, L"" );
        WindowsDeleteString( str );
    }
    IAsyncOpHttp_Release( op );

    hr = IHttpClient_GetBufferAsync( client, NULL, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IAsyncOpHttp_Release( op );
    hr = IHttpClient_GetInputStreamAsync( client, NULL, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IAsyncOpHttp_Release( op );

    /* IHttpClient2 Try* variants */
    hr = IHttpClient2_TryGetAsync( client2, NULL, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    resp = NULL;
    hr = IAsyncOpHttp_GetResults( op, &resp );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    if (resp) IHttpResponseMessage_Release( resp );
    IAsyncOpHttp_Release( op );

    hr = IHttpClient2_TrySendRequestAsync( client2, NULL, (void **)&op );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    IAsyncOpHttp_Release( op );

    hr = IHttpClient_QueryInterface( client, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IWebClosable_Close( closable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    ref = IWebClosable_Release( closable );
    ok( ref == 2, "got ref %ld.\n", ref );

    IHttpContent_Release( content );
    ref = IHttpClient2_Release( client2 );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IHttpClient_Release( client );
    ok( ref == 0, "got ref %ld.\n", ref );

    ref = IActivationFactory_Release( (IActivationFactory *)req_factory );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( (IActivationFactory *)str_factory );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void test_HttpMethod(void)
{
    IHttpMethodFactory *method_factory = (void *)0xdeadbeef;
    IHttpMethodStatics *method_statics = (void *)0xdeadbeef;
    IActivationFactory *factory = (void *)0xdeadbeef;
    IWebStringable *stringable = (void *)0xdeadbeef;
    IHttpMethod *method = (void *)0xdeadbeef;
    HSTRING str;
    HRESULT hr;
    LONG ref;

    get_factory( L"Windows.Web.Http.HttpMethod", &factory );
    if (!factory)
    {
        win_skip( "Windows.Web.Http.HttpMethod runtimeclass not registered, skipping tests.\n" );
        return;
    }
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpMethodStatics, (void **)&method_statics );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpMethodFactory, (void **)&method_factory );
    ok( hr == S_OK, "got hr %#lx.\n", hr );

    check_nointerface( factory, &IID_IHttpMethod );

    hr = IHttpMethodStatics_get_Get( method_statics, &method );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_interface( method, &IID_IHttpMethod );
    check_interface( method, &IID_IStringable_local );
    check_runtimeclass_str( __LINE__, (IInspectable *)method, L"Windows.Web.Http.HttpMethod" );
    hr = IHttpMethod_get_Method( method, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"GET" );
    WindowsDeleteString( str );
    hr = IHttpMethod_QueryInterface( method, &IID_IStringable_local, (void **)&stringable );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IWebStringable_ToString( stringable, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"GET" );
    WindowsDeleteString( str );
    IWebStringable_Release( stringable );
    ref = IHttpMethod_Release( method );
    ok( ref == 0, "got ref %ld.\n", ref );

    hr = IHttpMethodStatics_get_Post( method_statics, &method );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpMethod_get_Method( method, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"POST" );
    WindowsDeleteString( str );
    IHttpMethod_Release( method );

    hr = WindowsCreateString( L"CUSTOM", 6, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpMethodFactory_Create( method_factory, str, &method );
    WindowsDeleteString( str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    hr = IHttpMethod_get_Method( method, &str );
    ok( hr == S_OK, "got hr %#lx.\n", hr );
    check_string( str, L"CUSTOM" );
    WindowsDeleteString( str );
    ref = IHttpMethod_Release( method );
    ok( ref == 0, "got ref %ld.\n", ref );

    ref = IActivationFactory_Release( (IActivationFactory *)method_statics );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( (IActivationFactory *)method_factory );
    ok( ref == 1, "got ref %ld.\n", ref );
    ref = IActivationFactory_Release( factory );
    ok( ref == 1, "got ref %ld.\n", ref );
}

static void flat_check_iids_( unsigned int line, void *iface, const GUID *const *required,
                             unsigned int required_count, unsigned int expected_count, const char *what )
{
    ULONG count = 0;
    IID *iids = NULL;
    HRESULT hr;
    unsigned int i, j;

    hr = IInspectable_GetIids( (IInspectable *)iface, &count, &iids );
    ok_(__FILE__, line)( hr == S_OK, "%s: GetIids returned %#lx.\n", what, hr );
    ok_(__FILE__, line)( count == expected_count, "%s: GetIids count %lu, expected %u.\n",
                         what, count, expected_count );
    for (i = 0; i < required_count; i++)
    {
        BOOL found = FALSE;
        for (j = 0; j < count; j++)
            if (IsEqualGUID( required[i], &iids[j] )) found = TRUE;
        ok_(__FILE__, line)( found, "%s: GetIids missing expected IID %u.\n", what, i );
    }
    CoTaskMemFree( iids );
}

static void flat_check_canonical_( unsigned int line, void *iface, void *expected_primary, const char *what )
{
    void *unk = NULL, *insp = NULL, *agile = NULL;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &IID_IUnknown, &unk );
    ok_(__FILE__, line)( hr == S_OK && unk, "%s: QI(IUnknown) returned %#lx, %p.\n", what, hr, unk );
    if (expected_primary)
        ok_(__FILE__, line)( unk == expected_primary, "%s: QI(IUnknown) gave %p, expected %p.\n",
                             what, unk, expected_primary );

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &IID_IInspectable, &insp );
    ok_(__FILE__, line)( hr == S_OK && insp == unk, "%s: QI(IInspectable) returned %#lx, %p.\n",
                         what, hr, insp );

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &IID_IAgileObject, &agile );
    ok_(__FILE__, line)( hr == S_OK && agile == unk, "%s: QI(IAgileObject) returned %#lx, %p.\n",
                         what, hr, agile );

    if (unk) IUnknown_Release( (IUnknown *)unk );
    if (insp) IUnknown_Release( (IUnknown *)insp );
    if (agile) IUnknown_Release( (IUnknown *)agile );
}

static void flat_check_tracker_( unsigned int line, void *iface, BOOL expect_ok, const char *what )
{
    void *tracker = NULL;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &IID_IReferenceTracker_wine, &tracker );
    if (expect_ok)
    {
        ok_(__FILE__, line)( hr == S_OK && tracker, "%s: tracker QI returned %#lx, %p.\n",
                             what, hr, tracker );
        if (SUCCEEDED(hr) && tracker) IUnknown_Release( (IUnknown *)tracker );
    }
    else
        ok_(__FILE__, line)( hr == E_NOINTERFACE && !tracker,
                             "%s: tracker QI returned %#lx, %p.\n", what, hr, tracker );
}

static void flat_check_bogus_( unsigned int line, void *iface, const char *what )
{
    void *out = (void *)0xdeadbeef;
    HRESULT hr;

    hr = IUnknown_QueryInterface( (IUnknown *)iface, &IID_Bogus_test, &out );
    ok_(__FILE__, line)( hr == E_NOINTERFACE && !out,
                         "%s: bogus QI returned %#lx, %p.\n", what, hr, out );
}

#define flat_check_iids( iface, req, reqn, total, what ) \
    flat_check_iids_( __LINE__, iface, req, reqn, total, what )
#define flat_check_canonical( iface, primary, what ) \
    flat_check_canonical_( __LINE__, iface, primary, what )
#define flat_check_tracker( iface, expect, what ) \
    flat_check_tracker_( __LINE__, iface, expect, what )
#define flat_check_bogus( iface, what ) \
    flat_check_bogus_( __LINE__, iface, what )

static void *flat_vtbl( void *iface )
{
    return *(void **)iface;
}

static void *flat_slot( void *iface, unsigned int slot )
{
    return ((void **)flat_vtbl( iface ))[slot];
}

static HRESULT flat_call_getter2( void *iface, unsigned int slot, void **out )
{
    HRESULT (WINAPI *fn)( void *, void ** ) = (void *)flat_slot( iface, slot );
    return fn( iface, out );
}

static HRESULT flat_call_create_u32( void *iface, UINT32 capacity, void **out )
{
    HRESULT (WINAPI *fn)( void *, UINT32, void ** ) = (void *)flat_slot( iface, 6 );
    return fn( iface, capacity, out );
}

static HRESULT flat_call_hstr2( void *iface, unsigned int slot, HSTRING name, HSTRING value )
{
    HRESULT (WINAPI *fn)( void *, HSTRING, HSTRING ) = (void *)flat_slot( iface, slot );
    return fn( iface, name, value );
}

static HRESULT flat_call_reader_from_buffer( void *factory, void *buffer, void **out )
{
    HRESULT (WINAPI *fn)( void *, void *, void * ) = (void *)flat_slot( factory, 6 );
    return fn( factory, buffer, out );
}

static HRESULT flat_call_cred_create_scheme( void *factory_iface, HSTRING scheme, void **out )
{
    HRESULT (WINAPI *fn)( void *, HSTRING, void ** ) = (void *)flat_slot( factory_iface, 6 );
    return fn( factory_iface, scheme, out );
}

static IActivationFactory *get_dll_factory( const WCHAR *name )
{
    HMODULE module = GetModuleHandleW( L"windows.web.dll" );
    HRESULT (WINAPI *dll_get_factory)( HSTRING, IActivationFactory ** );
    IActivationFactory *factory = NULL;
    HSTRING str = NULL;
    HRESULT hr;

    if (!module) module = LoadLibraryW( L"windows.web.dll" );
    ok( !!module, "windows.web.dll not loaded.\n" );
    if (!module) return NULL;

    dll_get_factory = (void *)GetProcAddress( module, "DllGetActivationFactory" );
    ok( !!dll_get_factory, "DllGetActivationFactory not found.\n" );
    if (!dll_get_factory) return NULL;

    hr = WindowsCreateString( name, wcslen( name ), &str );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = dll_get_factory( str, &factory );
    WindowsDeleteString( str );
    ok( hr == S_OK && factory, "DllGetActivationFactory(%s) returned %#lx, %p.\n",
        debugstr_w(name), hr, factory );
    return factory;
}

static void test_flat_objects(void)
{
    static const GUID *client_faces[] =
        { &IID_IHttpClient, &IID_IHttpClient2, &IID_web_IClosable };
    static const GUID *client_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpClientFactory };
    static const GUID *request_faces[] =
        { &IID_IHttpRequestMessage, &IID_web_IClosable };
    static const GUID *request_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpRequestMessageFactory };
    static const GUID *response_faces[] =
        { &IID_IHttpResponseMessage, &IID_web_IClosable };
    static const GUID *response_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpResponseMessageFactory };
    static const GUID *content_faces[] =
        { &IID_IHttpContent, &IID_web_IClosable, &IID_IStringable_local };
    static const GUID *stream_content_faces[] =
        { &IID_IHttpContent, &IID_web_IClosable };
    static const GUID *string_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpStringContentFactory };
    static const GUID *stream_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpStreamContentFactory };
    static const GUID *buffer_content_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpBufferContentFactory };
    static const GUID *method_faces[] =
        { &IID_IHttpMethod, &IID_IStringable_local };
    static const GUID *method_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpMethodFactory, &IID_IHttpMethodStatics };
    static const GUID *filter_factory_faces[] = { &IID_IActivationFactory };
    static const GUID *filter_faces[] =
        { &IID_web_IHttpBaseProtocolFilter, &IID_web_IHttpBaseProtocolFilter2,
          &IID_web_IHttpBaseProtocolFilter3, &IID_web_IHttpBaseProtocolFilter4,
          &IID_web_IHttpFilter, &IID_web_IClosable };
    static const GUID *request_header_faces[] =
        { &IID_http_headers_iterator, &IID_IMap_HSTRING_HSTRING_h,
          &IID_IIterable_KVP_HSTRING_HSTRING_h, &IID_IMapView_HSTRING_HSTRING_h,
          &IID_IHttpRequestHeaderCollection };
    static const GUID *response_header_faces[] =
        { &IID_http_headers_iterator, &IID_IMap_HSTRING_HSTRING_h,
          &IID_IIterable_KVP_HSTRING_HSTRING_h, &IID_IMapView_HSTRING_HSTRING_h,
          &IID_IHttpResponseHeaderCollection };
    static const GUID *content_header_faces[] =
        { &IID_http_headers_iterator, &IID_IMap_HSTRING_HSTRING_h,
          &IID_IIterable_KVP_HSTRING_HSTRING_h, &IID_IMapView_HSTRING_HSTRING_h,
          &IID_IHttpContentHeaderCollection };
    static const GUID *header_val_faces[] =
        { &header_val_coll_test_iids[0], &header_val_coll_test_iids[1],
          &header_val_coll_test_iids[2], &header_val_coll_test_iids[3],
          &header_val_coll_test_iids[4], &header_val_coll_test_iids[5],
          &header_val_coll_test_iids[6], &header_val_coll_test_iids[7],
          &IID_IHttpCacheDirectiveHeaderValueCollection };
    static const GUID *kvp_faces[] = { &IID_IKVP_HSTRING_HSTRING };
    static const GUID *iter_faces[] = { &IID_IIterator_KVP_HSTRING_HSTRING };
    static const GUID *async_op_required[] =
        { &IID_IAsyncOperationWithProgress_HttpResponseMessage_HttpProgress,
          &IID_IAsyncOpWithProg_HttpResponse_SDK, &IID_IAsyncInfo };
    static const GUID *buffer_factory_faces[] =
        { &IID_IActivationFactory, &IID_IBufferFactory_s };
    static const GUID *buffer_faces[] =
        { &IID_IBuffer_s, &IID_IBufferByteAccess_local };
    static const GUID *reader_factory_faces[] =
        { &IID_IActivationFactory, &IID_IDataReaderFactory_s, &IID_IDataReaderStatics_s };
    static const GUID *reader_faces[] = { &IID_IDataReader_s };
    static const GUID *cred_factory_faces[] =
        { &IID_IActivationFactory, &IID_IHttpCredentialsHeaderValueFactory,
          &IID_IHttpCredentialsHeaderValueStatics };
    static const GUID *cred_header_faces[] =
        { &IID_IHttpCredentialsHeaderValue, &IID_IStringable_local };

    IActivationFactory *factory, *buffer_factory, *reader_factory, *cred_factory;
    IInspectable *inspectable;
    IHttpClient *client;
    IHttpClientFactory *client_factory;
    IHttpClient2 *client2;
    IHttpRequestMessage *request;
    IHttpResponseMessage *response;
    IHttpContent *content;
    IHttpMethod *method;
    IHttpMethodFactory *method_factory;
    IHttpMethodStatics *method_statics;
    IHttpHeaderCollection *headers;
    IAsyncOpHttp *op;
    IAsyncInfo *async_info;
    IWebClosable *closable;
    IWebStringable *stringable;
    void *map = NULL, *iter = NULL, *kvp = NULL;
    void *subcol = NULL, *cache_dir = NULL, *val_coll = NULL;
    void *client_factory_iface = NULL, *factory_face = NULL, *statics_iface = NULL;
    void *byte_access = NULL, *cred_str = NULL, *cred_header = NULL;
    void *data_reader = NULL;
    void *buf = NULL;
    HSTRING str = NULL, str2 = NULL;
    HRESULT hr;

    /* HttpClient factory and client */
    get_factory( L"Windows.Web.Http.HttpClient", &factory );
    if (!factory) return;
    flat_check_iids( factory, client_factory_faces, 2, 2, "HttpClient factory" );
    flat_check_tracker( factory, TRUE, "HttpClient factory" );
    flat_check_bogus( factory, "HttpClient factory" );
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpClientFactory, &client_factory_iface );
    ok( hr == S_OK, "QI IHttpClientFactory returned %#lx.\n", hr );
    flat_check_canonical( client_factory_iface, factory, "HttpClient factory face" );
    client_factory = client_factory_iface;
    hr = IHttpClientFactory_Create( client_factory, NULL, &client );
    ok( hr == S_OK, "IHttpClientFactory_Create returned %#lx.\n", hr );
    flat_check_iids( client, client_faces, 3, 3, "HttpClient" );
    check_runtimeclass_str( __LINE__, (IInspectable *)client, L"Windows.Web.Http.HttpClient" );
    hr = IHttpClient_QueryInterface( client, &IID_IHttpClient2, (void **)&client2 );
    ok( hr == S_OK, "QI IHttpClient2 returned %#lx.\n", hr );
    flat_check_canonical( client2, client, "HttpClient2 face" );
    flat_check_tracker( client, FALSE, "HttpClient" );
    flat_check_bogus( client, "HttpClient" );
    IUnknown_Release( (IUnknown *)client2 );
    hr = IHttpClient_GetAsync( client, NULL, (void **)&op );
    ok( hr == S_OK, "IHttpClient_GetAsync returned %#lx.\n", hr );
    flat_check_iids( op, async_op_required, ARRAY_SIZE(async_op_required), 12, "async operation" );
    hr = IAsyncOpHttp_QueryInterface( op, &IID_IAsyncInfo, (void **)&async_info );
    ok( hr == S_OK, "QI IAsyncInfo returned %#lx.\n", hr );
    flat_check_canonical( async_info, op, "async operation info face" );
    flat_check_tracker( op, FALSE, "async operation" );
    flat_check_bogus( op, "async operation" );
    IUnknown_Release( (IUnknown *)async_info );
    IUnknown_Release( (IUnknown *)op );
    hr = IHttpClient_QueryInterface( client, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable returned %#lx.\n", hr );
    flat_check_canonical( closable, client, "HttpClient closable face" );
    IWebClosable_Release( closable );
    IHttpClient_Release( client );
    IUnknown_Release( (IUnknown *)client_factory_iface );
    IUnknown_Release( (IUnknown *)factory );

    /* HttpRequestMessage factory and instance + headers */
    get_factory( L"Windows.Web.Http.HttpRequestMessage", &factory );
    if (!factory) return;
    flat_check_iids( factory, request_factory_faces, 2, 2, "HttpRequestMessage factory" );
    flat_check_tracker( factory, TRUE, "HttpRequestMessage factory" );
    flat_check_bogus( factory, "HttpRequestMessage factory" );
    hr = WindowsCreateString( L"Windows.Web.Http.HttpRequestMessage", 35, &str );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = RoActivateInstance( str, &inspectable );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoActivateInstance(HttpRequestMessage) returned %#lx.\n", hr );
    request = (IHttpRequestMessage *)inspectable;
    flat_check_iids( request, request_faces, 2, 2, "HttpRequestMessage" );
    check_runtimeclass_str( __LINE__, inspectable, L"Windows.Web.Http.HttpRequestMessage" );
    hr = IInspectable_QueryInterface( inspectable, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable returned %#lx.\n", hr );
    flat_check_canonical( closable, request, "HttpRequestMessage closable face" );
    flat_check_tracker( request, TRUE, "HttpRequestMessage" );
    flat_check_bogus( request, "HttpRequestMessage" );
    IWebClosable_Release( closable );

    headers = NULL;
    hr = IHttpRequestMessage_get_Headers( request, &headers );
    ok( hr == S_OK, "request get_Headers returned %#lx.\n", hr );
    flat_check_iids( headers, request_header_faces, 5, 5, "request header collection" );
    flat_check_canonical( headers, NULL, "request header collection" );
    flat_check_tracker( headers, TRUE, "request header collection" );
    flat_check_bogus( headers, "request header collection" );
    hr = IUnknown_QueryInterface( (IUnknown *)headers, &IID_IHttpRequestHeaderCollection, &factory_face );
    ok( hr == S_OK && factory_face == headers, "request header collection QI gave %#lx, %p.\n",
        hr, factory_face );
    if (factory_face) IUnknown_Release( (IUnknown *)factory_face );

    hr = IUnknown_QueryInterface( (IUnknown *)headers, &IID_IHttpCacheDirectiveHeaderValueCollection, &subcol );
    ok( hr == S_OK && subcol, "header cache directive QI returned %#lx, %p.\n", hr, subcol );
    if (subcol)
    {
        flat_check_iids( subcol, header_val_faces, 9, 9, "header cache directive subcol" );
        check_runtimeclass_str( __LINE__, (IInspectable *)subcol,
                                L"Windows.Web.Http.Headers.HttpCacheDirectiveHeaderValueCollection" );
        flat_check_tracker( subcol, FALSE, "header subcollection" );
        flat_check_bogus( subcol, "header subcollection" );
        hr = IUnknown_QueryInterface( (IUnknown *)subcol,
                                      &IID_IHttpCacheDirectiveHeaderValueCollection, &cache_dir );
        ok( hr == S_OK, "QI cache directive face returned %#lx.\n", hr );
        flat_check_canonical( cache_dir, subcol, "header subcollection cache-dir face" );
        IUnknown_Release( (IUnknown *)cache_dir );
        IUnknown_Release( (IUnknown *)subcol );
    }

    hr = flat_call_getter2( headers, 6, &val_coll );
    ok( hr == S_OK && val_coll, "request header get_Accept returned %#lx, %p.\n", hr, val_coll );
    if (val_coll)
    {
        flat_check_iids( val_coll, header_val_faces, 9, 9, "header value collection" );
        flat_check_tracker( val_coll, TRUE, "header value collection" );
        flat_check_bogus( val_coll, "header value collection" );
        flat_check_canonical( val_coll, val_coll, "header value collection" );
        IUnknown_Release( (IUnknown *)val_coll );
    }

    hr = WindowsCreateString( L"X-Test", 6, &str );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = WindowsCreateString( L"1", 1, &str2 );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = flat_call_hstr2( headers, 33, str, str2 );
    ok( hr == S_OK, "request header Append returned %#lx.\n", hr );
    WindowsDeleteString( str );
    WindowsDeleteString( str2 );

    hr = IUnknown_QueryInterface( (IUnknown *)headers, &IID_IIterable_KVP_HSTRING_HSTRING_h, &map );
    ok( hr == S_OK && map, "header iterable QI returned %#lx, %p.\n", hr, map );
    if (map)
    {
        hr = flat_call_getter2( map, 6, &iter );
        ok( hr == S_OK && iter, "header iterable First returned %#lx, %p.\n", hr, iter );
        if (iter)
        {
            flat_check_iids( iter, iter_faces, 1, 1, "header iterator" );
            flat_check_tracker( iter, TRUE, "header iterator" );
            flat_check_bogus( iter, "header iterator" );
            flat_check_canonical( iter, iter, "header iterator" );
            hr = flat_call_getter2( iter, 6, &kvp );
            ok( hr == S_OK && kvp, "iterator get_Current returned %#lx, %p.\n", hr, kvp );
            if (kvp)
            {
                flat_check_iids( kvp, kvp_faces, 1, 1, "header key-value pair" );
                flat_check_tracker( kvp, TRUE, "header key-value pair" );
                flat_check_bogus( kvp, "header key-value pair" );
                flat_check_canonical( kvp, kvp, "header key-value pair" );
                IUnknown_Release( (IUnknown *)kvp );
            }
            IUnknown_Release( (IUnknown *)iter );
        }
        IUnknown_Release( (IUnknown *)map );
    }

    IUnknown_Release( (IUnknown *)headers );
    IHttpRequestMessage_Release( request );
    IUnknown_Release( (IUnknown *)factory );

    /* HttpResponseMessage factory and instance + headers */
    get_factory( L"Windows.Web.Http.HttpResponseMessage", &factory );
    if (!factory) return;
    flat_check_iids( factory, response_factory_faces, 2, 2, "HttpResponseMessage factory" );
    flat_check_bogus( factory, "HttpResponseMessage factory" );
    hr = WindowsCreateString( L"Windows.Web.Http.HttpResponseMessage", 36, &str );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = RoActivateInstance( str, &inspectable );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoActivateInstance(HttpResponseMessage) returned %#lx.\n", hr );
    response = (IHttpResponseMessage *)inspectable;
    flat_check_iids( response, response_faces, 2, 2, "HttpResponseMessage" );
    check_runtimeclass_str( __LINE__, inspectable, L"Windows.Web.Http.HttpResponseMessage" );
    hr = IInspectable_QueryInterface( inspectable, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable returned %#lx.\n", hr );
    flat_check_canonical( closable, response, "HttpResponseMessage closable face" );
    IWebClosable_Release( closable );
    flat_check_tracker( response, TRUE, "HttpResponseMessage" );
    flat_check_bogus( response, "HttpResponseMessage" );

    headers = NULL;
    hr = IHttpResponseMessage_get_Headers( response, &headers );
    ok( hr == S_OK, "response get_Headers returned %#lx.\n", hr );
    flat_check_iids( headers, response_header_faces, 5, 5, "response header collection" );
    flat_check_canonical( headers, headers, "response header collection" );
    flat_check_tracker( headers, TRUE, "response header collection" );
    flat_check_bogus( headers, "response header collection" );
    IUnknown_Release( (IUnknown *)headers );
    IHttpResponseMessage_Release( response );
    IUnknown_Release( (IUnknown *)factory );

    /* HttpStringContent factory and instance + content headers */
    get_factory( L"Windows.Web.Http.HttpStringContent", &factory );
    if (!factory) return;
    flat_check_iids( factory, string_factory_faces, 2, 2, "HttpStringContent factory" );
    flat_check_tracker( factory, TRUE, "HttpStringContent factory" );
    flat_check_bogus( factory, "HttpStringContent factory" );
    hr = WindowsCreateString( L"Windows.Web.Http.HttpStringContent", 35, &str );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = RoActivateInstance( str, &inspectable );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoActivateInstance(HttpStringContent) returned %#lx.\n", hr );
    content = (IHttpContent *)inspectable;
    flat_check_iids( content, content_faces, 3, 3, "HttpStringContent" );
    check_runtimeclass_str( __LINE__, inspectable, L"Windows.Web.Http.HttpStringContent" );
    hr = IInspectable_QueryInterface( inspectable, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable returned %#lx.\n", hr );
    flat_check_canonical( closable, content, "HttpStringContent closable face" );
    IWebClosable_Release( closable );
    hr = IInspectable_QueryInterface( inspectable, &IID_IStringable_local, (void **)&stringable );
    ok( hr == S_OK, "QI IStringable returned %#lx.\n", hr );
    flat_check_canonical( stringable, content, "HttpStringContent stringable face" );
    IWebStringable_Release( stringable );
    flat_check_tracker( content, TRUE, "HttpStringContent" );
    flat_check_bogus( content, "HttpStringContent" );

    headers = NULL;
    hr = IHttpContent_get_Headers( content, &headers );
    ok( hr == S_OK, "content get_Headers returned %#lx.\n", hr );
    flat_check_iids( headers, content_header_faces, 5, 5, "content header collection" );
    flat_check_canonical( headers, headers, "content header collection" );
    flat_check_tracker( headers, TRUE, "content header collection" );
    flat_check_bogus( headers, "content header collection" );
    IUnknown_Release( (IUnknown *)headers );
    IHttpContent_Release( content );
    IUnknown_Release( (IUnknown *)factory );

    /* HttpStreamContent factory and instance */
    get_factory( L"Windows.Web.Http.HttpStreamContent", &factory );
    if (!factory) return;
    flat_check_iids( factory, stream_factory_faces, 2, 2, "HttpStreamContent factory" );
    flat_check_tracker( factory, TRUE, "HttpStreamContent factory" );
    flat_check_bogus( factory, "HttpStreamContent factory" );
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpStreamContentFactory, &factory_face );
    ok( hr == S_OK, "QI IHttpStreamContentFactory returned %#lx.\n", hr );
    flat_check_canonical( factory_face, factory, "HttpStreamContent factory face" );
    IUnknown_Release( (IUnknown *)factory_face );
    hr = WindowsCreateString( L"Windows.Web.Http.HttpStreamContent", 34, &str );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = RoActivateInstance( str, &inspectable );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoActivateInstance(HttpStreamContent) returned %#lx.\n", hr );
    content = (IHttpContent *)inspectable;
    flat_check_iids( content, stream_content_faces, 2, 2, "HttpStreamContent" );
    check_runtimeclass_str( __LINE__, inspectable, L"Windows.Web.Http.HttpStreamContent" );
    hr = IInspectable_QueryInterface( inspectable, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable returned %#lx.\n", hr );
    flat_check_canonical( closable, content, "HttpStreamContent closable face" );
    IWebClosable_Release( closable );
    flat_check_tracker( content, TRUE, "HttpStreamContent" );
    flat_check_bogus( content, "HttpStreamContent" );
    IHttpContent_Release( content );
    IUnknown_Release( (IUnknown *)factory );

    /* HttpBufferContent factory */
    factory = get_dll_factory( L"Windows.Web.Http.HttpBufferContent" );
    if (factory)
    {
        flat_check_iids( factory, buffer_content_factory_faces, 2, 2, "HttpBufferContent factory" );
        flat_check_tracker( factory, TRUE, "HttpBufferContent factory" );
        flat_check_bogus( factory, "HttpBufferContent factory" );
        IUnknown_Release( (IUnknown *)factory );
    }

    /* HttpMethod factory and instance */
    get_factory( L"Windows.Web.Http.HttpMethod", &factory );
    if (!factory) return;
    flat_check_iids( factory, method_factory_faces, 3, 3, "HttpMethod factory" );
    flat_check_tracker( factory, TRUE, "HttpMethod factory" );
    flat_check_bogus( factory, "HttpMethod factory" );
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpMethodFactory, (void **)&method_factory );
    ok( hr == S_OK, "QI IHttpMethodFactory returned %#lx.\n", hr );
    flat_check_canonical( method_factory, factory, "HttpMethod factory face" );
    hr = IActivationFactory_QueryInterface( factory, &IID_IHttpMethodStatics, (void **)&method_statics );
    ok( hr == S_OK, "QI IHttpMethodStatics returned %#lx.\n", hr );
    flat_check_canonical( method_statics, factory, "HttpMethod statics face" );
    hr = IHttpMethodStatics_get_Get( method_statics, &method );
    ok( hr == S_OK, "IHttpMethodStatics_get_Get returned %#lx.\n", hr );
    flat_check_iids( method, method_faces, 2, 2, "HttpMethod" );
    check_runtimeclass_str( __LINE__, (IInspectable *)method, L"Windows.Web.Http.HttpMethod" );
    hr = IHttpMethod_QueryInterface( method, &IID_IStringable_local, (void **)&stringable );
    ok( hr == S_OK, "QI IStringable returned %#lx.\n", hr );
    flat_check_canonical( stringable, method, "HttpMethod stringable face" );
    IWebStringable_Release( stringable );
    flat_check_tracker( method, TRUE, "HttpMethod" );
    flat_check_bogus( method, "HttpMethod" );
    IHttpMethod_Release( method );
    IUnknown_Release( (IUnknown *)method_factory );
    IUnknown_Release( (IUnknown *)method_statics );
    IUnknown_Release( (IUnknown *)factory );

    /* HttpBaseProtocolFilter factory and instance */
    get_factory( L"Windows.Web.Http.Filters.HttpBaseProtocolFilter", &factory );
    if (!factory) return;
    flat_check_iids( factory, filter_factory_faces, 1, 1, "HttpBaseProtocolFilter factory" );
    flat_check_tracker( factory, TRUE, "HttpBaseProtocolFilter factory" );
    flat_check_bogus( factory, "HttpBaseProtocolFilter factory" );
    hr = WindowsCreateString( L"Windows.Web.Http.Filters.HttpBaseProtocolFilter", 47, &str );
    ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
    hr = RoActivateInstance( str, &inspectable );
    WindowsDeleteString( str );
    ok( hr == S_OK, "RoActivateInstance(HttpBaseProtocolFilter) returned %#lx.\n", hr );
    flat_check_iids( inspectable, filter_faces, 6, 6, "HttpBaseProtocolFilter" );
    check_runtimeclass_str( __LINE__, inspectable, L"Windows.Web.Http.Filters.HttpBaseProtocolFilter" );
    hr = IInspectable_QueryInterface( inspectable, &IID_web_IClosable, (void **)&closable );
    ok( hr == S_OK, "QI IClosable returned %#lx.\n", hr );
    flat_check_canonical( closable, inspectable, "HttpBaseProtocolFilter closable face" );
    IWebClosable_Release( closable );
    flat_check_tracker( inspectable, FALSE, "HttpBaseProtocolFilter" );
    flat_check_bogus( inspectable, "HttpBaseProtocolFilter" );
    IUnknown_Release( inspectable );
    IUnknown_Release( (IUnknown *)factory );

    /* Windows.Storage.Streams.Buffer + DataReader factories and instances */
    buffer_factory = get_dll_factory( L"Windows.Storage.Streams.Buffer" );
    if (!buffer_factory) return;
    flat_check_iids( buffer_factory, buffer_factory_faces, 2, 2, "Buffer factory" );
    flat_check_tracker( buffer_factory, TRUE, "Buffer factory" );
    flat_check_bogus( buffer_factory, "Buffer factory" );
    hr = flat_call_create_u32( buffer_factory, 32, &buf );
    ok( hr == S_OK && buf, "IBufferFactory::Create returned %#lx, %p.\n", hr, buf );
    if (buf)
    {
        flat_check_iids( buf, buffer_faces, 2, 2, "Buffer" );
        check_runtimeclass_str( __LINE__, (IInspectable *)buf, L"Windows.Storage.Streams.IBuffer" );
        flat_check_tracker( buf, TRUE, "Buffer" );
        flat_check_bogus( buf, "Buffer" );
        hr = IUnknown_QueryInterface( (IUnknown *)buf, &IID_IBufferByteAccess_local, &byte_access );
        ok( hr == S_OK && byte_access, "QI IBufferByteAccess returned %#lx, %p.\n", hr, byte_access );
        flat_check_canonical( byte_access, buf, "Buffer byte-access face" );
        IUnknown_Release( (IUnknown *)byte_access );
    }

    reader_factory = get_dll_factory( L"Windows.Storage.Streams.DataReader" );
    if (reader_factory)
    {
        flat_check_iids( reader_factory, reader_factory_faces, 3, 3, "DataReader factory" );
        flat_check_tracker( reader_factory, TRUE, "DataReader factory" );
        flat_check_bogus( reader_factory, "DataReader factory" );
        hr = IUnknown_QueryInterface( (IUnknown *)reader_factory, &IID_IDataReaderStatics_s, &statics_iface );
        ok( hr == S_OK, "QI IDataReaderStatics returned %#lx.\n", hr );
        flat_check_canonical( statics_iface, reader_factory, "DataReader statics face" );
        IUnknown_Release( (IUnknown *)statics_iface );
        if (buf)
        {
            hr = flat_call_reader_from_buffer( reader_factory, buf, &data_reader );
            ok( hr == S_OK && data_reader, "DataReader FromBuffer returned %#lx, %p.\n", hr, data_reader );
            if (data_reader)
            {
                flat_check_iids( data_reader, reader_faces, 1, 1, "DataReader" );
                check_runtimeclass_str( __LINE__, (IInspectable *)data_reader,
                                        L"Windows.Storage.Streams.DataReader" );
                flat_check_tracker( data_reader, TRUE, "DataReader" );
                flat_check_bogus( data_reader, "DataReader" );
                flat_check_canonical( data_reader, data_reader, "DataReader" );
                IUnknown_Release( (IUnknown *)data_reader );
            }
        }
        IUnknown_Release( (IUnknown *)reader_factory );
    }
    if (buf) IUnknown_Release( (IUnknown *)buf );
    IUnknown_Release( (IUnknown *)buffer_factory );

    /* HttpCredentialsHeaderValue factory + header object */
    cred_factory = get_dll_factory( L"Windows.Web.Http.Headers.HttpCredentialsHeaderValue" );
    if (cred_factory)
    {
        flat_check_iids( cred_factory, cred_factory_faces, 3, 3, "HttpCredentialsHeaderValue factory" );
        flat_check_tracker( cred_factory, TRUE, "HttpCredentialsHeaderValue factory" );
        flat_check_bogus( cred_factory, "HttpCredentialsHeaderValue factory" );
        hr = IUnknown_QueryInterface( (IUnknown *)cred_factory,
                                      &IID_IHttpCredentialsHeaderValueFactory, &factory_face );
        ok( hr == S_OK, "QI credentials factory face returned %#lx.\n", hr );
        flat_check_canonical( factory_face, cred_factory, "credentials factory face" );
        hr = IUnknown_QueryInterface( (IUnknown *)cred_factory,
                                      &IID_IHttpCredentialsHeaderValueStatics, &statics_iface );
        ok( hr == S_OK, "QI credentials statics face returned %#lx.\n", hr );
        flat_check_canonical( statics_iface, cred_factory, "credentials statics face" );
        IUnknown_Release( (IUnknown *)statics_iface );

        hr = WindowsCreateString( L"Basic", 5, &str );
        ok( hr == S_OK, "WindowsCreateString returned %#lx.\n", hr );
        hr = flat_call_cred_create_scheme( factory_face, str, &cred_header );
        WindowsDeleteString( str );
        ok( hr == S_OK && cred_header, "CreateFromScheme returned %#lx, %p.\n", hr, cred_header );
        if (cred_header)
        {
            flat_check_iids( cred_header, cred_header_faces, 2, 2, "HttpCredentialsHeaderValue" );
            check_runtimeclass_str( __LINE__, (IInspectable *)cred_header,
                                    L"Windows.Web.Http.Headers.HttpCredentialsHeaderValue" );
            flat_check_tracker( cred_header, TRUE, "HttpCredentialsHeaderValue" );
            flat_check_bogus( cred_header, "HttpCredentialsHeaderValue" );
            hr = IUnknown_QueryInterface( (IUnknown *)cred_header, &IID_IStringable_local, &cred_str );
            ok( hr == S_OK, "QI IStringable returned %#lx.\n", hr );
            flat_check_canonical( cred_str, cred_header, "HttpCredentialsHeaderValue stringable face" );
            IUnknown_Release( (IUnknown *)cred_str );
            IUnknown_Release( (IUnknown *)cred_header );
        }
        IUnknown_Release( (IUnknown *)factory_face );
        IUnknown_Release( (IUnknown *)cred_factory );
    }
}

START_TEST(web)
{
    HRESULT hr;

    hr = RoInitialize( RO_INIT_MULTITHREADED );
    ok( hr == S_OK, "RoInitialize failed, hr %#lx\n", hr );

    test_HttpClientFactory();
    test_HttpRequestMessage();
    test_HttpResponseMessage();
    test_HttpClient();
    test_HttpMethod();
    test_flat_objects();

    RoUninitialize();
}

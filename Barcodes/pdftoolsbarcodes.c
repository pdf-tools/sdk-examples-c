/****************************************************************************
 *
 * File:            pdftoolsbarcodes.c
 *
 * Usage:           pdftoolsbarcodes <inputPath> <outputPath> <barcodesPath>
 *                  
 * Title:           Extract barcodes from a PDF
 *                  
 * Description:     Detect barcodes in a PDF document and write them as XML.
 *                  The processed PDF is written to the output path; the
 *                  recognized barcodes (value, type, page, and bounding box)
 *                  are written to a separate XML file.
 *                  
 * Author:          PDF Tools AG
 *
 * Copyright:       Copyright (C) 2026 PDF Tools AG, Switzerland
 *                  Permission to use, copy, modify, and distribute this
 *                  software and its documentation for any purpose and without
 *                  fee is hereby granted, provided that the above copyright
 *                  notice appear in all copies and that both that copyright
 *                  notice and this permission notice appear in supporting
 *                  documentation. This software is provided "as is" without
 *                  express or implied warranty.
 *
 ***************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "PdfTools.h"

#include <locale.h>
#include "compat.h"


#define MIN(a, b)     (((a) < (b) ? (a) : (b)))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof(a)[0])

#define GOTO_CLEANUP_IF_NULL_PRINT_ERROR(inVar, ...)                                           \
    do                                                                                         \
    {                                                                                          \
        if ((inVar) == NULL)                                                                   \
        {                                                                                      \
            nBufSize = PdfTools_GetLastErrorMessage(NULL, 0);                                  \
            PdfTools_GetLastErrorMessage(szErrorBuff, MIN(ARRAY_SIZE(szErrorBuff), nBufSize)); \
            _tprintf(__VA_ARGS__);                                                             \
            iRet = 1;                                                                          \
            goto cleanup;                                                                      \
        }                                                                                      \
    } while (0);

#define GOTO_CLEANUP_IF_FALSE_PRINT_ERROR(outBool, ...)                                        \
    do                                                                                         \
    {                                                                                          \
        if ((outBool) == FALSE)                                                                \
        {                                                                                      \
            nBufSize = PdfTools_GetLastErrorMessage(NULL, 0);                                  \
            PdfTools_GetLastErrorMessage(szErrorBuff, MIN(ARRAY_SIZE(szErrorBuff), nBufSize)); \
            _tprintf(__VA_ARGS__);                                                             \
            iRet = 1;                                                                          \
            goto cleanup;                                                                      \
        }                                                                                      \
    } while (0);

int Usage()
{
    printf("Usage: pdftoolsbarcodes <inputPath> <outputPath> <barcodesPath>.\n");
    printf("return codes:\n");
    printf("    0: Successful completion\n");
    printf("    1: Execution failed\n");

    return 1;
}

void PDFTOOLS_CALL WarningHandler(void* pContext, const TCHAR* szMessage, TPdfToolsOcr_WarningCategory iCategory,
                                  int iPageNo, const TCHAR* szContext)
{
    if (iPageNo > 0)
        _tprintf(_T("- %d: %s (%s page %d)\n"), iCategory, szMessage, szContext, iPageNo);
    else
        _tprintf(_T("- %d: %s (%s)\n"), iCategory, szMessage, szContext);
}

int _tmain(int argc, TCHAR* argv[])
{
    int    iRet = 0;
    size_t nBufSize;
    TCHAR  szErrorBuff[1024];

    setlocale(LC_CTYPE, "");


    // Check command line parameters
    if (argc < 4 || argc > 4)
    {
        return Usage();
    }

    TCHAR*                       szInPath        = argv[1];
    TCHAR*                       szOutPath       = argv[2];
    TCHAR*                       szBarcodesPath  = argv[3];
    FILE*                        pInStream       = NULL;
    FILE*                        pOutStream      = NULL;
    FILE*                        pBarcodesStream = NULL;
    TPdfToolsPdf_Document*       pInDoc          = NULL;
    TPdfToolsPdf_Document*       pOutDoc         = NULL;
    TPdfToolsOcr_Engine*         pEngine         = NULL;
    TPdfToolsOcr_OcrOptions*     pOptions        = NULL;
    TPdfToolsOcr_BarcodeOptions* pBarcodeOptions = NULL;
    TPdfToolsOcr_PageOptions*    pPageOptions    = NULL;
    TPdfToolsOcr_Processor*      pProcessor      = NULL;

    // Initialize library
    PdfTools_Initialize();

    // By default, a test license key is active. In this case, a watermark is added to the output. 
    // If you have a license key, please uncomment the following call and set the license key.
    // GOTO_CLEANUP_IF_FALSE_PRINT_ERROR(PdfTools_Sdk_Initialize(_T("<-- insert license key -->"), NULL),
    //                                     _T("Failed to set the license key. %s (ErrorCode: 0x%08x).\n"), szErrorBuff,
    //                                     PdfTools_GetLastError());

    // Create the barcode reader OCR engine
    pEngine = PdfToolsOcr_Engine_Create(_T("barcodes"));
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pEngine,
                                     _T("Failed to create the barcode reader OCR engine. %s (ErrorCode: 0x%08x).\n"),
                                     szErrorBuff, PdfTools_GetLastError());

    // Open input document
    pInStream = _tfopen(szInPath, _T("rb"));
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pInStream, _T("Failed to open the input file \"%s\" for reading.\n"), szInPath);
    TPdfToolsSys_StreamDescriptor inDesc;
    PdfToolsSysCreateFILEStreamDescriptor(&inDesc, pInStream, 0);
    pInDoc = PdfToolsPdf_Document_Open(&inDesc, _T(""));
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(
        pInDoc, _T("Failed to create a document from the input file \"%s\". %s (ErrorCode: 0x%08x).\n"), szInPath,
        szErrorBuff, PdfTools_GetLastError());

    // Configure OCR options for barcode extraction
    pOptions = PdfToolsOcr_OcrOptions_New();
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pOptions, _T("Failed to create OCR options. %s (ErrorCode: 0x%08x).\n"),
                                     szErrorBuff, PdfTools_GetLastError());

    // Create stream for barcodes XML output
    pBarcodesStream = _tfopen(szBarcodesPath, _T("wb+"));
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pBarcodesStream, _T("Failed to create barcodes XML file \"%s\" for writing.\n"),
                                     szBarcodesPath);
    TPdfToolsSys_StreamDescriptor barcodesDesc;
    PdfToolsSysCreateFILEStreamDescriptor(&barcodesDesc, pBarcodesStream, 0);

    // Configure barcode handling: extract detected barcodes as XML
    pBarcodeOptions = PdfToolsOcr_OcrOptions_GetBarcodeOptions(pOptions);
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pBarcodeOptions, _T("Failed to get barcode options. %s (ErrorCode: 0x%08x).\n"),
                                     szErrorBuff, PdfTools_GetLastError());
    GOTO_CLEANUP_IF_FALSE_PRINT_ERROR(
        PdfToolsOcr_BarcodeOptions_SetMode(pBarcodeOptions, ePdfToolsOcr_BarcodeHandling_Extract),
        _T("Failed to set barcode mode. %s (ErrorCode: 0x%08x).\n"), szErrorBuff, PdfTools_GetLastError());
    GOTO_CLEANUP_IF_FALSE_PRINT_ERROR(PdfToolsOcr_BarcodeOptions_SetXmlOutputStream(pBarcodeOptions, &barcodesDesc),
                                      _T("Failed to set barcode XML output stream. %s (ErrorCode: 0x%08x).\n"),
                                      szErrorBuff, PdfTools_GetLastError());

    // Configure page OCR: process all non-empty pages so the barcode engine runs on each
    pPageOptions = PdfToolsOcr_OcrOptions_GetPageOptions(pOptions);
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pPageOptions, _T("Failed to get page options. %s (ErrorCode: 0x%08x).\n"),
                                     szErrorBuff, PdfTools_GetLastError());
    GOTO_CLEANUP_IF_FALSE_PRINT_ERROR(
        PdfToolsOcr_PageOptions_SetMode(pPageOptions, ePdfToolsOcr_PageProcessingMode_All),
        _T("Failed to set page processing mode. %s (ErrorCode: 0x%08x).\n"), szErrorBuff, PdfTools_GetLastError());

    // Create the OCR processor and add a warning handler
    pProcessor = PdfToolsOcr_Processor_New();
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pProcessor, _T("Failed to create OCR processor. %s (ErrorCode: 0x%08x).\n"),
                                     szErrorBuff, PdfTools_GetLastError());
    GOTO_CLEANUP_IF_FALSE_PRINT_ERROR(PdfToolsOcr_Processor_AddWarningHandler(pProcessor, NULL, WarningHandler),
                                      _T("Failed to add warning handler. %s (ErrorCode: 0x%08x).\n"), szErrorBuff,
                                      PdfTools_GetLastError());

    // Create stream for output PDF
    pOutStream = _tfopen(szOutPath, _T("wb+"));
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pOutStream, _T("Failed to create output file \"%s\" for writing.\n"), szOutPath);
    TPdfToolsSys_StreamDescriptor outDesc;
    PdfToolsSysCreateFILEStreamDescriptor(&outDesc, pOutStream, 0);

    // Process the document: detect barcodes and write them to barcodesPath as XML
    pOutDoc = PdfToolsOcr_Processor_Process(pProcessor, pInDoc, pEngine, &outDesc, pOptions, NULL);
    GOTO_CLEANUP_IF_NULL_PRINT_ERROR(pOutDoc, _T("The processing has failed. %s (ErrorCode: 0x%08x).\n"), szErrorBuff,
                                     PdfTools_GetLastError());


    _tprintf(_T("Execution successful.\n"));

cleanup:
    if (pOutDoc)
        PdfToolsPdf_Document_Close(pOutDoc);
    PdfTools_Release(pProcessor);
    PdfTools_Release(pOptions);
    if (pEngine)
        PdfToolsOcr_Engine_Close(pEngine);
    if (pOutStream)
        fclose(pOutStream);
    if (pBarcodesStream)
        fclose(pBarcodesStream);
    if (pInDoc)
        PdfToolsPdf_Document_Close(pInDoc);
    if (pInStream)
        fclose(pInStream);

    PdfTools_Uninitialize();

    return iRet;
}

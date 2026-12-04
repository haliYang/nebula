function base64ToBytes(base64) {
  const binary = atob(base64);
  const bytes = new Uint8Array(binary.length);
  for (let index = 0; index < binary.length; index += 1) {
    bytes[index] = binary.charCodeAt(index);
  }
  return bytes;
}

function requestChunk(bridge, requestId, offset) {
  return new Promise((resolve, reject) => {
    const handler = (responseId, base64Data, last, error) => {
      if (responseId !== requestId) return;
      bridge.documentChunkReady.disconnect(handler);
      if (error) {
        reject(new Error(error));
        return;
      }
      resolve({
        data: base64ToBytes(base64Data),
        last,
      });
    };
    bridge.documentChunkReady.connect(handler);
    bridge.requestDocumentChunk(
      requestId, offset, 1024 * 1024);
  });
}

export function initializeHost(callback) {
  if (!window.qt?.webChannelTransport
      || typeof QWebChannel !== "function") {
    callback(null);
    return;
  }
  new QWebChannel(qt.webChannelTransport, channel => {
    window.nebula = channel.objects.nebula || null;
    callback(window.nebula);
  });
}

export async function readHostedDocumentBytes(bridge) {
  if (!bridge?.documentUrl) {
    return null;
  }
  const size = Number(bridge.documentSize || 0);
  if (size <= 0) {
    return null;
  }
  const chunks = [];
  let offset = 0;
  let requestIndex = 0;
  while (true) {
    const result = await requestChunk(
      bridge,
      `host-document-${Date.now()}-${requestIndex}`,
      offset);
    if (result.data.length) {
      chunks.push(result.data);
      offset += result.data.length;
    }
    if (result.last) break;
    requestIndex += 1;
  }
  const total = new Uint8Array(offset);
  let position = 0;
  for (const chunk of chunks) {
    total.set(chunk, position);
    position += chunk.length;
  }
  return total;
}

export async function readHostedDocumentText(bridge) {
  const bytes = await readHostedDocumentBytes(bridge);
  return bytes
    ? new TextDecoder("utf-8")
        .decode(bytes)
        .replace(/\r\n?/g, "\n")
    : null;
}

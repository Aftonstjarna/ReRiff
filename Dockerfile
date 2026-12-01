FROM docker.io/library/gcc:14-bookworm@sha256:5e927c284bf55a7dc796262e311a0703344f62f41f5621eb56843111b1d37e15 AS catalog-build
WORKDIR /src
COPY ServerSync/ /src/
RUN mkdir /out && g++ -std=c++17 -O2 -shared -fPIC -static-libstdc++ -static-libgcc \
    catalog.cpp -o /out/libreriff-catalog.so
RUN g++ -std=c++17 -O2 -shared -fPIC -static-libstdc++ -static-libgcc \
    news.cpp -o /out/libreriff-news.so

FROM docker.io/library/python:3.13-slim-bookworm@sha256:f0fa218d5b06f9b9235024fa061cde2cb141f726de52134471053d2d9b5324a3

LABEL org.opencontainers.image.source="https://github.com/Aftonstjarna/ReRiff"

ENV PYTHONDONTWRITEBYTECODE=1 \
    PYTHONUNBUFFERED=1 \
    RERIFF_DATA_DIR=/data
WORKDIR /app

COPY packaging/requirements.txt /app/packaging/requirements.txt
COPY docker/requirements.txt /app/docker/requirements.txt
RUN python -m pip install --no-cache-dir -r /app/docker/requirements.txt \
    && groupadd --gid 10001 reriff \
    && useradd --uid 10001 --gid 10001 --no-create-home reriff \
    && mkdir -p /data \
    && chown 10001:10001 /data

COPY vendor/riffapi-local-extended/ /app/server/
COPY VERSION /app/server/VERSION
COPY Progression/balance.py Progression/balance.json Progression/multiplayer.py /app/Progression/
COPY --from=catalog-build /out/libreriff-catalog.so /app/server/libreriff-catalog.so
COPY --from=catalog-build /out/libreriff-news.so /app/server/libreriff-news.so
COPY scripts/trace-server.py /app/trace-server.py
COPY packaging/logging_policy.py /app/packaging/logging_policy.py
COPY docker/server.py docker/healthcheck.py /app/docker/
COPY LICENSE /app/LICENSE
COPY ServerSync/third_party/LICENSE.MIT /app/licenses/nlohmann-json.txt

USER 10001:10001
VOLUME ["/data"]
EXPOSE 5144
HEALTHCHECK --interval=30s --timeout=3s --start-period=10s --retries=3 \
    CMD ["python", "/app/docker/healthcheck.py"]
CMD ["python", "/app/docker/server.py"]

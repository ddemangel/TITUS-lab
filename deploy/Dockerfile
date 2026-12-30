# Build only from a freshly validated packed/ directory. See docs/deploy.md.
FROM debian:trixie-slim
COPY bin/titus /usr/local/bin/titus
COPY lib/titus /usr/local/lib/titus
WORKDIR /work
USER 65532:65532
ENTRYPOINT ["/usr/local/bin/titus"]
CMD ["play"]

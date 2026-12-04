#
# Build rules for the Pebble SDK's build tool (waf). `pebble build` runs this.
# It is the SDK's standard project wscript, plus one change in configure() that
# turns off an expected linker warning; there is normally nothing to change.
#
# For every platform in package.json's targetPlatforms it compiles src/c/ into
# an app binary, then bundles all binaries plus the phone-side JavaScript in
# src/pkjs/ into one .pbw file in build/.
#
import os.path

top = '.'
out = 'build'


def options(ctx):
    ctx.load('pebble_sdk')


def configure(ctx):
    """
    This method is used to configure your build. ctx.load(`pebble_sdk`) automatically configures
    a build for each valid platform in `targetPlatforms`. Platform-specific configuration: add your
    change after calling ctx.load('pebble_sdk') and make sure to set the correct environment first.
    Universal configuration: add your change prior to calling ctx.load('pebble_sdk').
    """
    ctx.load('pebble_sdk')

    # The watch loads an app into RAM and runs it from there, so the SDK's
    # linker script puts code and data in one block that is readable,
    # writable and executable. Linkers from binutils 2.39 on (the toolchains
    # with GCC 12 and later) warn about that on every build ("has a LOAD
    # segment with RWX permissions"). It is expected for every Pebble app, so
    # the warning is turned off, where the linker knows the option, to keep
    # real warnings easy to spot.
    for platform in ctx.env.TARGET_PLATFORMS:
        env = ctx.all_envs[platform]
        if int(env.CC_VERSION[0]) >= 12:
            env.append_value('LINKFLAGS', ['-Wl,--no-warn-rwx-segments'])


def build(ctx):
    ctx.load('pebble_sdk')

    build_worker = os.path.exists('worker_src')
    binaries = []

    # Each platform has its own settings (compiler flags, headers); switch to
    # them per platform and switch back afterward for the bundle step.
    cached_env = ctx.env
    for platform in ctx.env.TARGET_PLATFORMS:
        ctx.env = ctx.all_envs[platform]
        ctx.set_group(ctx.env.PLATFORM_NAME)
        app_elf = '{}/pebble-app.elf'.format(ctx.env.BUILD_DIR)
        ctx.pbl_build(source=ctx.path.ant_glob('src/c/**/*.c'),
                      target=app_elf, bin_type='app')

        if build_worker:
            worker_elf = '{}/pebble-worker.elf'.format(ctx.env.BUILD_DIR)
            binaries.append({'platform': platform, 'app_elf': app_elf,
                             'worker_elf': worker_elf})
            ctx.pbl_build(source=ctx.path.ant_glob('worker_src/c/**/*.c'),
                          target=worker_elf, bin_type='worker')
        else:
            binaries.append({'platform': platform, 'app_elf': app_elf})
    ctx.env = cached_env

    ctx.set_group('bundle')
    ctx.pbl_bundle(binaries=binaries,
                   js=ctx.path.ant_glob(['src/pkjs/**/*.js',
                                         'src/pkjs/**/*.json']),
                   js_entry_file='src/pkjs/index.js')

module.exports = ({ file, options, env }) => {
    const Config = {
        parser: false,
        plugins: {}
    };
    if(options && options['postcss-cssnext']) Config.plugins['postcss-cssnext'] = options['postcss-cssnext'];
    if(options && options['autoprefixer'])    Config.plugins['autoprefixer']    = options['autoprefixer'];
    if(options && options['cssnano'])         Config.plugins['cssnano']         = options['cssnano'];
    return Config;
};
